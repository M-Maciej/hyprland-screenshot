#define WLR_USE_UNSTABLE

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fcntl.h>
#include <format>
#include <linux/input-event-codes.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_set>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/devices/IPointer.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/ipc/s1/S1.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/state/MonitorState.hpp>

static HANDLE PHANDLE = nullptr;

struct SHyprSelectState {
    bool        active   = false;
    bool        dragging = false;
    Vector2D    startPos = {0.0, 0.0};
    Vector2D    curPos   = {0.0, 0.0};
    std::string fifoPath;

    // Deferred delivery until after clean RENDER_POST frames finish on affected monitors
    std::string                   pendingFifo;
    std::string                   pendingResult;
    std::unordered_set<MONITORID> pendingMonitors;

    CHyprSignalListener onMouseMove;
    CHyprSignalListener onMouseButton;
    CHyprSignalListener onMouseAxis;
    CHyprSignalListener onKeyPress;
    CHyprSignalListener onRenderStage;

    SP<IPC::Socket1::SCommand> hyprctlCmd;
};

static UP<SHyprSelectState> g_state;

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

static bool damageAllMonitors() {
    if (!State::monitorState() || !g_pHyprRenderer)
        return false;

    bool anyEnabled = false;
    for (const auto& mon : State::monitorState()->monitors()) {
        if (!mon || !mon->m_enabled)
            continue;
        anyEnabled = true;
        g_pHyprRenderer->damageMonitor(mon);
        mon->scheduleFrame();
    }
    return anyEnabled;
}

static void writeFifoNonBlocking(const std::string& path, const std::string& payload) {
    if (path.empty())
        return;

    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || !S_ISFIFO(st.st_mode))
        return;

    int fd = open(path.c_str(), O_WRONLY | O_NONBLOCK);
    if (fd < 0)
        return;

    const char* ptr       = payload.data();
    size_t      remaining = payload.size();
    while (remaining > 0) {
        ssize_t n = write(fd, ptr, remaining);
        if (n <= 0)
            break;
        ptr += n;
        remaining -= static_cast<size_t>(n);
    }
    close(fd);
}

static void flushPendingResult() {
    if (!g_state || g_state->pendingFifo.empty())
        return;

    const std::string fifo   = std::move(g_state->pendingFifo);
    const std::string result = std::move(g_state->pendingResult);
    g_state->pendingFifo.clear();
    g_state->pendingResult.clear();
    g_state->pendingMonitors.clear();

    writeFifoNonBlocking(fifo, result + "\n");
}

static void finishSelection(const std::string& result, bool waitOneCleanFrame, double gx1 = 0, double gy1 = 0, double gx2 = 0, double gy2 = 0) {
    if (!g_state || !g_state->active)
        return;

    const std::string fifo = std::move(g_state->fifoPath);
    g_state->active        = false;
    g_state->dragging      = false;
    g_state->fifoPath.clear();

    if (Pointer::Cursor::overrideController)
        Pointer::Cursor::overrideController->unsetOverride(Pointer::Cursor::CURSOR_OVERRIDE_SPECIAL_ACTION);

    const bool damaged = damageAllMonitors();

    if (waitOneCleanFrame && damaged && State::monitorState()) {
        flushPendingResult();
        for (const auto& mon : State::monitorState()->monitors()) {
            if (!mon || !mon->m_enabled || !mon->m_dpmsStatus)
                continue;
            const double mx1 = mon->m_position.x;
            const double my1 = mon->m_position.y;
            const double mx2 = mx1 + mon->m_size.x;
            const double my2 = my1 + mon->m_size.y;
            if (gx2 > mx1 && gx1 < mx2 && gy2 > my1 && gy1 < my2)
                g_state->pendingMonitors.insert(mon->m_id);
        }
        if (!g_state->pendingMonitors.empty()) {
            g_state->pendingFifo   = fifo;
            g_state->pendingResult = result;
            return;
        }
    }

    writeFifoNonBlocking(fifo, result + "\n");
}

static std::string startSelection(const std::string& fifoPath) {
    if (!g_state)
        return "error: plugin not initialized";

    if (fifoPath.empty())
        return "error: missing fifo path";

    struct stat st{};
    if (stat(fifoPath.c_str(), &st) != 0 || !S_ISFIFO(st.st_mode))
        return "error: path is not a FIFO";

    // Flush or cancel any prior selection cleanly before starting a new one
    flushPendingResult();
    if (g_state->active)
        finishSelection("cancelled", false);

    g_state->active   = true;
    g_state->dragging = false;
    g_state->fifoPath = fifoPath;
    g_state->curPos   = Pointer::mgr() ? Pointer::mgr()->position() : Vector2D{0.0, 0.0};
    g_state->startPos = g_state->curPos;

    if (Pointer::Cursor::overrideController)
        Pointer::Cursor::overrideController->setOverride("crosshair", Pointer::Cursor::CURSOR_OVERRIDE_SPECIAL_ACTION);

    damageAllMonitors();
    return "ok";
}

static void addRect(Render::CRenderContext& ctx, double x, double y, double w, double h, const CHyprColor& color) {
    if (w <= 0.0 || h <= 0.0)
        return;
    CRectPassElement::SRectData data;
    data.box   = CBox{x, y, w, h};
    data.color = color;
    ctx.m_pass.add(makeUnique<CRectPassElement>(data));
}

static void onRenderStage(Event::SRenderStageEvent e) {
    if (!g_state)
        return;

    // After overlay clears, deliver selected geometry right after clean frames render on affected monitors
    if (e.stage == RENDER_POST && !g_state->active && !g_state->pendingFifo.empty()) {
        if (e.monitor)
            g_state->pendingMonitors.erase(e.monitor->m_id);
        if (g_state->pendingMonitors.empty())
            flushPendingResult();
        return;
    }

    if (!g_state->active || e.stage != RENDER_LAST_MOMENT || !e.monitor || !e.context.has_value())
        return;

    auto& ctx = e.context->get();
    // Never bake the selection overlay into grim / wlr-screencopy / screenshare frames
    if (ctx.m_renderingCapture || ctx.m_renderingSnapshot)
        return;

    const auto&  mon   = e.monitor;
    const double scale = mon->m_scale > 0.f ? static_cast<double>(mon->m_scale) : 1.0;
    const double monW  = mon->m_transformedSize.x;
    const double monH  = mon->m_transformedSize.y;

    const CHyprColor dimColor{0.0f, 0.0f, 0.0f, 0.28f};
    const CHyprColor borderOuter{0.0f, 0.0f, 0.0f, 0.75f};
    const CHyprColor borderColor{0.20f, 0.80f, 1.0f, 0.95f}; // rgba(33ccffee)

    if (!g_state->dragging) {
        addRect(ctx, 0.0, 0.0, monW, monH, dimColor);
        return;
    }

    const double gx1 = std::floor(std::min(g_state->startPos.x, g_state->curPos.x));
    const double gy1 = std::floor(std::min(g_state->startPos.y, g_state->curPos.y));
    const double gx2 = std::ceil(std::max(g_state->startPos.x, g_state->curPos.x));
    const double gy2 = std::ceil(std::max(g_state->startPos.y, g_state->curPos.y));

    const double rawX1 = (gx1 - mon->m_position.x) * scale;
    const double rawY1 = (gy1 - mon->m_position.y) * scale;
    const double rawX2 = (gx2 - mon->m_position.x) * scale;
    const double rawY2 = (gy2 - mon->m_position.y) * scale;

    const double lx1 = std::clamp(rawX1, 0.0, monW);
    const double ly1 = std::clamp(rawY1, 0.0, monH);
    const double lx2 = std::clamp(rawX2, 0.0, monW);
    const double ly2 = std::clamp(rawY2, 0.0, monH);

    if (lx2 <= lx1 || ly2 <= ly1) {
        addRect(ctx, 0.0, 0.0, monW, monH, dimColor);
        return;
    }

    // Four dim masks surrounding the crisp, undimmed selection cutout
    addRect(ctx, 0.0, 0.0, monW, ly1, dimColor);             // top
    addRect(ctx, 0.0, ly2, monW, monH - ly2, dimColor);      // bottom
    addRect(ctx, 0.0, ly1, lx1, ly2 - ly1, dimColor);        // left
    addRect(ctx, lx2, ly1, monW - lx2, ly2 - ly1, dimColor); // right

    // Selection border drawn outside the cutout so selected edge pixels stay clean
    const double bw = std::max(1.0, std::round(2.0 * scale));
    const double ow = std::max(1.0, std::round(1.0 * scale));

    const bool hasTop    = rawY1 >= 0.0 && rawY1 <= monH;
    const bool hasBottom = rawY2 >= 0.0 && rawY2 <= monH;
    const bool hasLeft   = rawX1 >= 0.0 && rawX1 <= monW;
    const bool hasRight  = rawX2 >= 0.0 && rawX2 <= monW;

    const double outL = std::clamp(lx1 - bw - ow, 0.0, monW);
    const double outT = std::clamp(ly1 - bw - ow, 0.0, monH);
    const double outR = std::clamp(lx2 + bw + ow, 0.0, monW);
    const double outB = std::clamp(ly2 + bw + ow, 0.0, monH);

    if (hasTop)
        addRect(ctx, outL, outT, outR - outL, std::min(ow, monH - outT), borderOuter);
    if (hasBottom)
        addRect(ctx, outL, std::max(0.0, outB - ow), outR - outL, std::min(ow, outB), borderOuter);
    if (hasLeft)
        addRect(ctx, outL, outT, std::min(ow, monW - outL), outB - outT, borderOuter);
    if (hasRight)
        addRect(ctx, std::max(0.0, outR - ow), outT, std::min(ow, outR), outB - outT, borderOuter);

    const double inL = std::clamp(lx1 - bw, 0.0, monW);
    const double inT = std::clamp(ly1 - bw, 0.0, monH);
    const double inR = std::clamp(lx2 + bw, 0.0, monW);
    const double inB = std::clamp(ly2 + bw, 0.0, monH);

    if (hasTop)
        addRect(ctx, inL, inT, inR - inL, std::min(bw, ly1 - inT), borderColor);
    if (hasBottom)
        addRect(ctx, inL, ly2, inR - inL, std::min(bw, inB - ly2), borderColor);
    if (hasLeft)
        addRect(ctx, inL, inT, std::min(bw, lx1 - inL), inB - inT, borderColor);
    if (hasRight)
        addRect(ctx, lx2, inT, std::min(bw, inR - lx2), inB - inT, borderColor);
}

static void onMouseMove(Vector2D pos, Event::SCallbackInfo& info) {
    if (!g_state || !g_state->active)
        return;

    // Swallow motion before Hyprland updates pointer/window focus or sends wl_pointer::leave
    info.cancelled  = true;
    g_state->curPos = pos;

    if (g_state->dragging)
        damageAllMonitors();
}

static void onMouseButton(IPointer::SButtonEvent e, Event::SCallbackInfo& info) {
    if (!g_state || !g_state->active)
        return;

    info.cancelled = true;

    const Vector2D pos = Pointer::mgr() ? Pointer::mgr()->position() : g_state->curPos;

    if (e.button == BTN_RIGHT && e.state == WL_POINTER_BUTTON_STATE_PRESSED) {
        finishSelection("cancelled", false);
        return;
    }

    if (e.button == BTN_LEFT) {
        if (e.state == WL_POINTER_BUTTON_STATE_PRESSED) {
            g_state->startPos = pos;
            g_state->curPos   = pos;
            g_state->dragging = true;
            damageAllMonitors();
        } else if (e.state == WL_POINTER_BUTTON_STATE_RELEASED && g_state->dragging) {
            g_state->curPos = pos;
            const int x1 = static_cast<int>(std::floor(std::min(g_state->startPos.x, g_state->curPos.x)));
            const int y1 = static_cast<int>(std::floor(std::min(g_state->startPos.y, g_state->curPos.y)));
            const int x2 = static_cast<int>(std::ceil(std::max(g_state->startPos.x, g_state->curPos.x)));
            const int y2 = static_cast<int>(std::ceil(std::max(g_state->startPos.y, g_state->curPos.y)));
            const int w  = x2 - x1;
            const int h  = y2 - y1;

            if (w < 2 || h < 2)
                finishSelection("cancelled", false);
            else
                finishSelection(std::format("{},{} {}x{}", x1, y1, w, h), true, x1, y1, x2, y2);
        }
    }
}

static void onMouseAxis(IPointer::SAxisEvent /*e*/, Event::SCallbackInfo& info) {
    if (!g_state || !g_state->active)
        return;

    // Prevent scrolling the webpage under the cursor while selecting
    info.cancelled = true;
}

static void onKeyPress(IKeyboard::SKeyEvent e, Event::SCallbackInfo& info) {
    if (!g_state || !g_state->active)
        return;

    // Always allow key RELEASES through so modifier keys (SUPER/SHIFT from hotkey) never stick
    if (e.state != WL_KEYBOARD_KEY_STATE_PRESSED)
        return;

    info.cancelled = true;

    if (e.keycode == KEY_ESC)
        finishSelection("cancelled", false);
}

static IPC::Socket1::SResponse onHyprSelectCmd(const IPC::Socket1::SRequest& req) {
    std::string args = req.command;
    if (args.starts_with("hyprselect"))
        args = args.substr(std::string("hyprselect").size());

    while (!args.empty() && args.front() == ' ')
        args.erase(args.begin());

    if (args == "ping" || args.empty())
        return "pong";

    if (args == "version")
        return "1.2.1";

    if (args == "cancel") {
        flushPendingResult();
        finishSelection("cancelled", false);
        return "ok";
    }

    if (args.starts_with("start ")) {
        std::string path = args.substr(6);
        while (!path.empty() && path.front() == ' ')
            path.erase(path.begin());
        return startSelection(path);
    }

    return "error: usage: hyprselect <ping|start <fifo>|cancel>";
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    const std::string HASH        = __hyprland_api_get_hash();
    const std::string CLIENT_HASH = __hyprland_api_get_client_hash();

    if (HASH != CLIENT_HASH) {
        HyprlandAPI::addNotification(
            PHANDLE,
            "[hyprselect] Version mismatch: rebuild plugin against running Hyprland headers (hyprpm update)",
            CHyprColor{1.0f, 0.2f, 0.2f, 1.0f},
            5000);
        throw std::runtime_error("[hyprselect] Hyprland version mismatch");
    }

    g_state = makeUnique<SHyprSelectState>();

    g_state->onMouseMove = Event::bus()->m_events.input.mouse.move.listen(
        [](Vector2D pos, Event::SCallbackInfo& info) { onMouseMove(pos, info); });

    g_state->onMouseButton = Event::bus()->m_events.input.mouse.button.listen(
        [](IPointer::SButtonEvent e, Event::SCallbackInfo& info) { onMouseButton(e, info); });

    g_state->onMouseAxis = Event::bus()->m_events.input.mouse.axis.listen(
        [](IPointer::SAxisEvent e, Event::SCallbackInfo& info) { onMouseAxis(e, info); });

    g_state->onKeyPress = Event::bus()->m_events.input.keyboard.key.listen(
        [](IKeyboard::SKeyEvent e, Event::SCallbackInfo& info) { onKeyPress(e, info); });

    g_state->onRenderStage = Event::bus()->m_events.render.stage.listen(
        [](Event::SRenderStageEvent e) { onRenderStage(e); });

    g_state->hyprctlCmd = HyprlandAPI::registerHyprCtlCommand(
        PHANDLE,
        IPC::Socket1::SCommand{
            .name    = "hyprselect",
            .match   = IPC::Socket1::COMMAND_MATCH_PREFIX,
            .handler = onHyprSelectCmd,
        });

    if (!g_state->hyprctlCmd) {
        g_state.reset();
        throw std::runtime_error("[hyprselect] Failed to register hyprctl command");
    }

    return {"hyprselect", "Zero-freeze compositor-native region selector for hyprland-screenshot", "M-Maciej", "1.2.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    if (g_state) {
        flushPendingResult();
        if (g_state->active)
            finishSelection("cancelled", false);
        g_state.reset();
    }
}

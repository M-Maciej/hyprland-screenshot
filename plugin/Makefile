CXX ?= g++
ifneq (,$(findstring g++,$(CXX)))
    EXTRA_FLAGS = --no-gnu-unique
else
    EXTRA_FLAGS =
endif

CXXFLAGS ?= -O2
override CXXFLAGS += -shared -fPIC -std=c++2b

all:
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(EXTRA_FLAGS) main.cpp -o hyprselect.so `pkg-config --cflags hyprland pixman-1`

clean:
	rm -f ./hyprselect.so

CC = ccache g++

C_SOURCES := $(shell find src -type f -name "*.c" | grep -v "main" | cut -d"/" -f2-)
CPP_SOURCES += $(shell find src -type f -name "*.cpp" | grep -v "main" | cut -d"/" -f2-)
CPP_TESTS := $(shell find tests -type f -name "*.cpp" | cut -d"/" -f2-)

OBJDIR := src/
TESTDIR := tests/

OBJECTS := $(addprefix $(OBJDIR), $(C_SOURCES:.c=.o))
OBJECTS += $(addprefix $(OBJDIR), $(CPP_SOURCES:.cpp=.o))

PY_CFLAGS  := $(shell python3-config --includes)
PY_LDFLAGS := $(shell python3-config --ldflags --embed)

TESTS := $(addprefix $(TESTDIR), $(CPP_TESTS:.cpp=.o))

INCLUDES := src

GTEST_CFLAGS := $(shell pkg-config --cflags gtest 2>/dev/null)
GTEST_LIBS := $(shell pkg-config --libs gtest_main 2>/dev/null) -lpthread

# Optimization / Debug flags
# OPT := -Ofast
OPT := -g

# Build rules
%.o: %.c
	gcc -I$(INCLUDES) $(OPT) -c -fPIC $< -o $@

%.o: %.cpp
	$(CC) -I$(INCLUDES) $(PY_CFLAGS) $(OPT) -c -fPIC $< -o $@

fcp-cpp.so: $(OBJECTS)
	$(CC) $(OPT) $^ -shared $(PY_LDFLAGS) -o $@

# Format all C/C++ source and header files. Excluded from formatting:
# - signal_parser* : legacy reasons (see exclusion below)
# - json.hpp : vendored file, keep bit-identical to upstream
clang-format:
	@ find "$(shell pwd)"/src "$(shell pwd)"/tests -not -name "signal_parser*" \
		-not -name "json.hpp" \
		| grep --regexp='.*\.\(cpp\|hpp\|c\|h\)$$' \
		| xargs -P $(shell nproc) -I "{}" sh -c 'echo "CLANG-Format -> {}" && clang-format -i -style=Webkit "{}" || true'

# Optional: to check if everything is formatted (CI/linting)
clang-format-check:
	@ find "$(shell pwd)"/src "$(shell pwd)"/tests -not -name "signal_parser*" \
		-not -name "json.hpp" \
		| grep --regexp='.*\.\(cpp\|hpp\|c\|h\)$$' \
		| xargs -P $(shell nproc) -I "{}" sh -c 'echo "CLANG-Format [CHECK] -> {}" && clang-format --dry-run -Werror -style=Webkit "{}"'


install:
	@mkdir -p /usr/lib/fcp-cpp
	@mkdir -p /usr/include/fcp-cpp
	@cp fcp-cpp.so /usr/lib/fcp-cpp
	@cp src/*.h src/*.hpp /usr/include/fcp-cpp
	@ldconfig -n -v /usr/lib

clean:
	rm -rf *.so
	rm -rf src/*.o
	rm -rf tests/*.o

$(TESTS): tests/%.o: tests/%.cpp
	$(CC) -std=c++17 -I$(INCLUDES) $(PY_CFLAGS) $(OPT) $(GTEST_CFLAGS) -c $< -o $@

test: $(OBJECTS) $(TESTS)
	@echo "Linking tests..."
	$(CC) $(OPT) $^ $(GTEST_LIBS) $(PY_LDFLAGS) -o test_exec
	@echo "Running tests..."
	@./test_exec


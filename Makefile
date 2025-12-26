CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread -I./src

# Directories
SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = bin

# Source files
COMMON_SRCS = $(wildcard $(SRC_DIR)/common/*.cpp)
SERVER_SRCS = $(wildcard $(SRC_DIR)/server/*.cpp) $(COMMON_SRCS)
CLIENT_SRCS = $(wildcard $(SRC_DIR)/client/*.cpp) $(COMMON_SRCS)

# Object files
SERVER_OBJS = $(SERVER_SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)
CLIENT_OBJS = $(CLIENT_SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)

# Binaries
SERVER_BIN = $(BIN_DIR)/server
CLIENT_BIN = $(BIN_DIR)/client

# Targets
all: $(SERVER_BIN) $(CLIENT_BIN)

$(SERVER_BIN): $(SERVER_OBJS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(CLIENT_BIN): $(CLIENT_OBJS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)

.PHONY: all clean

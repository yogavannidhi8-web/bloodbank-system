CC = gcc
CFLAGS = -Wall -Wextra -Iinclude -Ilib -I/mingw64/include/cjson -DSQLITE_THREADSAFE=1
LDFLAGS = -lmicrohttpd -lsqlite3 -lcjson -lpthread

# Source files for the build
SRC = src/main.c src/server.c src/database.c src/utils.c src/auth.c src/router.c src/handlers.c

# Target binary
TARGET = bloodbank_server.exe

all: $(TARGET)

$(TARGET): $(SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -rf build $(TARGET)

.PHONY: all clean

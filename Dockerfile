# ============================================================================
# Hospital Blood Bank Automation System — Docker Deployment
# Base: debian:bookworm-slim | Exposed Port: 8888
# ============================================================================

FROM debian:bookworm-slim

# 1. Install required compiler toolchain and library dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc \
    make \
    libmicrohttpd-dev \
    libsqlite3-dev \
    libcjson-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# 2. Set runtime working directory
WORKDIR /app

# 3. Copy source files, C backend code, and frontend assets into container
COPY . .

# 4. Compile the C backend. Overriding CFLAGS ensures that the MSYS2-specific Windows paths 
# in the Makefile are dynamically rewritten to standard Debian Linux include paths.
RUN make CFLAGS="-Wall -Wextra -Iinclude -I/usr/include/cjson -DSQLITE_THREADSAFE=1"

# 5. Build directory placement & relocation as requested by target entrypoint command
RUN mkdir -p build && mv bloodbank_server.exe build/bloodbank_server.exe

# 6. Expose default libmicrohttpd web server port
EXPOSE 8888

# 7. Define entrypoint binary path
CMD ["./build/bloodbank_server.exe"]

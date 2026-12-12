FROM ubuntu:24.04 AS build
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake git libdrogon-dev libjsoncpp-dev uuid-dev zlib1g-dev libssl-dev libpq-dev libmariadb-dev libmariadb-dev-compat libsqlite3-dev libhiredis-dev libyaml-cpp-dev libbrotli-dev libc-ares-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt .
COPY src ./src
RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j1

FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    libdrogon1t64 libpq5 libjsoncpp25 ca-certificates curl \
    && rm -rf /var/lib/apt/lists/* || true
WORKDIR /app
COPY --from=build /src/build/eduquality /app/eduquality
COPY static ./static
EXPOSE 8080
CMD ["/app/eduquality"]

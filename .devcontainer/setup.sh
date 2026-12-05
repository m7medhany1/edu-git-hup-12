#!/usr/bin/env bash
set -e
sudo apt-get update
sudo apt-get install -y libdrogon-dev libjsoncpp-dev uuid-dev zlib1g-dev libssl-dev libpq-dev postgresql libmariadb-dev libmariadb-dev-compat libsqlite3-dev libhiredis-dev libyaml-cpp-dev libbrotli-dev libc-ares-dev
sudo service postgresql start
sudo -u postgres psql -c "CREATE USER eduquality WITH PASSWORD 'eduquality' SUPERUSER;" || true
sudo -u postgres psql -c "CREATE DATABASE eduquality OWNER eduquality;" || true
for f in db/migrations/*.sql; do PGPASSWORD=eduquality psql -h localhost -U eduquality -d eduquality -f "$f" || true; done
# keep conda out of the build: its OpenSSL does not match the system one
export PATH="$(echo "$PATH" | tr ':' '\n' | grep -v conda | paste -sd:)"
unset LD_LIBRARY_PATH
rm -rf build
cmake -B build && cmake --build build -j2
echo "Done. Run: ./build/eduquality   (service postgresql start after restart)"

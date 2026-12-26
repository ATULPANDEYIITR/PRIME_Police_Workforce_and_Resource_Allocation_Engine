# Build the native allocation engine in an isolated stage.
FROM debian:bookworm-slim AS engine-builder
RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential cmake \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY include/ include/
COPY src/ src/
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build /build --config Release --parallel 2 \
    && cmake --install /build --prefix /opt/prime

# The runtime contains Python and the compiled PRIME CLI, but no compiler toolchain.
FROM python:3.13-slim-bookworm AS runtime
ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    PYTHONPATH=/app \
    PRIME_DATA_DIR=/var/lib/prime \
    PRIME_DB_PATH=/var/lib/prime/prime.sqlite3 \
    PRIME_EXECUTABLE=/opt/prime/bin/prime
RUN groupadd --gid 10001 prime \
    && useradd --uid 10001 --gid prime --no-create-home --shell /usr/sbin/nologin prime \
    && mkdir -p /app /var/lib/prime \
    && chown -R prime:prime /var/lib/prime
WORKDIR /app
COPY requirements.txt ./
RUN python -m pip install --no-cache-dir --disable-pip-version-check -r requirements.txt
COPY --from=engine-builder /opt/prime/bin/prime /opt/prime/bin/prime
COPY app/ /app/app/
USER 10001:10001
EXPOSE 8080
HEALTHCHECK --interval=30s --timeout=5s --start-period=15s --retries=3 \
    CMD python -c "import urllib.request; urllib.request.urlopen('http://127.0.0.1:8080/health/ready', timeout=3).read()"
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8080", "--workers", "1"]

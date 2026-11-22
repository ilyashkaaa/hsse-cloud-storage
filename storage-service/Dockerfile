FROM drogonframework/drogon:latest

WORKDIR /app

RUN apt-get update && apt-get install -y --no-install-recommends \
    libcurl4-openssl-dev \
    libgtest-dev \
    && rm -rf /var/lib/apt/lists/*

COPY . /app

RUN mkdir -p build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release && \
    cmake --build . --target storage_service storage_unit_tests && \
    ./storage_unit_tests

ENV STORAGE_SERVER_HOST=0.0.0.0
ENV STORAGE_SERVER_PORT=8082
EXPOSE 8082

ENTRYPOINT ["/app/build/storage_service"]


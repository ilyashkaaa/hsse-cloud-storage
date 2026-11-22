FROM drogonframework/drogon:latest

WORKDIR /app

RUN apt-get update && apt-get install -y --no-install-recommends \
    libcurl4-openssl-dev \
    libssl-dev \
    libgtest-dev \
    libboost-all-dev \
    git \
    && rm -rf /var/lib/apt/lists/*

COPY . /app

RUN mkdir -p build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release && \
    cmake --build . --target notification_service

ENV SERVER_HOST=0.0.0.0
ENV SERVER_PORT=8081
EXPOSE 8081

ENTRYPOINT ["/app/build/notification_service"]

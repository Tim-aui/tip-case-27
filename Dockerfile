# syntax=docker/dockerfile:1

# ---- сборка ----------------------------------------------------------------
FROM debian:bookworm-slim AS build
RUN apt-get update \
    && apt-get install -y --no-install-recommends g++ make cmake libsqlite3-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt README.md ./
COPY cmake cmake
COPY examples examples
COPY include include
COPY src src
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build -j"$(nproc)" \
    && cmake --install build --prefix /opt/stockkeeper --strip

# ---- итоговый образ: без компилятора и исходников ---------------------------
FROM debian:bookworm-slim
RUN apt-get update \
    && apt-get install -y --no-install-recommends libsqlite3-0 libstdc++6 tzdata \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --uid 1000 --create-home stockkeeper \
    && install -d -o stockkeeper -g stockkeeper /data
COPY --from=build /opt/stockkeeper /usr/local
USER stockkeeper
# База, файл сессии, копии и CSV живут в томе и переживают удаление контейнера
WORKDIR /data
VOLUME /data
ENTRYPOINT ["stockkeeper"]
CMD ["help"]

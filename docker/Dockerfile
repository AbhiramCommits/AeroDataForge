# syntax=docker/dockerfile:1
# Reproducible Linux build + run environment for AeroDataForge.
#
#   builder: Ubuntu 24.04 with cmake, g++, python3, JDK 17 and Maven.
#            Compiles the C++ core, runs the tests, publishes two release
#            cycles, and packages the Spring Boot service.
#   runtime: minimal Ubuntu image with a JRE 17 and the published releases.

FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        make \
        python3 \
        python3-pytest \
        sqlite3 \
        curl \
        ca-certificates \
        openjdk-17-jdk \
        maven \
        git \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY cpp ./cpp
COPY pipeline ./pipeline
COPY data ./data
COPY service ./service
COPY Makefile ./

# Build and test the C++ core (offline: GoogleTest, SQLite and JSON are vendored).
RUN make build && ctest --test-dir build --output-on-failure

# Publish the two fixture release cycles, exactly as the CI pipeline does.
RUN python3 pipeline/publish_cycle.py \
        --aerodata /src/build/aerodata \
        --apt data/fixtures/nasr_apt.txt \
        --nav data/fixtures/nasr_nav.txt \
        --awy data/fixtures/nasr_awy.txt \
        --metar data/fixtures/metar_cycle1.txt \
        --taf data/fixtures/taf_cycle1.txt \
        --cycle-id 2026-CYCLE-11 --effective-date 2026-10-29 \
    && python3 pipeline/publish_cycle.py \
        --aerodata /src/build/aerodata \
        --apt data/fixtures/nasr_apt.txt \
        --nav data/fixtures/nasr_nav.txt \
        --awy data/fixtures/nasr_awy.txt \
        --metar data/fixtures/metar_cycle2.txt \
        --taf data/fixtures/taf_cycle2.txt \
        --cycle-id 2026-CYCLE-12 --effective-date 2026-11-26 \
        --allow-removals

RUN cd service && ./mvnw -B -q -DskipTests package

FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive \
    AERODATA_RELEASES_DIR=/app/out/releases
RUN apt-get update && apt-get install -y --no-install-recommends \
        openjdk-17-jre-headless \
        sqlite3 \
        curl \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=builder /src/out /app/out
COPY --from=builder /src/service/target/aerodata-service-*.jar /app/aerodata-service.jar

EXPOSE 8080
HEALTHCHECK --interval=15s --timeout=3s --start-period=30s --retries=5 \
    CMD curl -fsS http://localhost:8080/actuator/health || exit 1
ENTRYPOINT ["java", "-jar", "/app/aerodata-service.jar"]

# AeroDataForge build and release entry points.
#
# The Makefile is deliberately thin: each target delegates to the same command a
# CI stage runs, so local results and pipeline results are directly comparable.

BUILD_DIR      ?= build
BUILD_TYPE     ?= Release
CMAKE          ?= cmake
CTEST          ?= ctest
PYTHON         ?= python3
PYTEST         ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,$(PYTHON)) -m pytest
AERODATA       := $(CURDIR)/$(BUILD_DIR)/aerodata
RELEASES       := $(CURDIR)/out/releases
CYCLE_ID       ?=
ALLOW_REMOVALS ?=
CYCLE_ARGS      = $(if $(CYCLE_ID),--cycle-id $(CYCLE_ID),) $(if $(ALLOW_REMOVALS),--allow-removals,)

.PHONY: fetch-real publish-real bench-real all build test test-cpp test-python test-service publish serve clean format coverage fixtures venv

all: build

build:
	$(CMAKE) -S cpp -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	$(CMAKE) --build $(BUILD_DIR) -j

test: test-cpp test-python test-service

test-cpp: build
	$(CTEST) --test-dir $(BUILD_DIR) --output-on-failure

test-python:
	$(PYTEST) pipeline/tests

test-service:
	cd service && ./mvnw -B test

publish: build
	$(PYTHON) pipeline/publish_cycle.py \
		--aerodata $(AERODATA) \
		--apt data/fixtures/nasr_apt.txt \
		--nav data/fixtures/nasr_nav.txt \
		--awy data/fixtures/nasr_awy.txt \
		--metar data/fixtures/metar_cycle1.txt \
		--taf data/fixtures/taf_cycle1.txt \
		$(CYCLE_ARGS)

serve:
	cd service && AERODATA_RELEASES_DIR=$(RELEASES) ./mvnw spring-boot:run

clean:
	rm -rf $(BUILD_DIR) out service/target coverage

format:
	clang-format -i $$(find cpp/include cpp/src cpp/tests -name '*.cpp' -o -name '*.hpp')

fixtures:
	$(PYTHON) pipeline/tools/generate_fixtures.py

venv:
	$(PYTHON) -m venv .venv
	.venv/bin/pip install -r pipeline/requirements-dev.txt

coverage:
	$(CMAKE) -S cpp -B build-cov -DCMAKE_BUILD_TYPE=Debug -DAERODATA_COVERAGE=ON
	$(CMAKE) --build build-cov -j
	$(CTEST) --test-dir build-cov --output-on-failure
	mkdir -p out
	gcovr build-cov -r . --filter 'cpp/(src|include)/' --exclude 'third_party' \
		--xml out/coverage.xml --html out/coverage.html --print-summary

.PHONY: build-cov
build-cov: coverage

# Real data: download the current FAA cycle and live weather, publish, check, benchmark.
LIVE    := data/live
RESULTS := docs/results

fetch-real:
	$(PYTHON) pipeline/fetch_data.py nasr
	$(PYTHON) pipeline/fetch_data.py weather
	$(PYTHON) pipeline/fetch_data.py weather-day

publish-real: build
	mkdir -p $(RESULTS)
	$(PYTHON) pipeline/publish_cycle.py --aerodata $(BUILD_DIR)/aerodata --no-prior --out-root out/real \
		--apt $(LIVE)/APT.txt --nav $(LIVE)/NAV.txt --awy $(LIVE)/AWY.txt --fix $(LIVE)/FIX.txt \
		--metar $(LIVE)/metar.txt --taf $(LIVE)/taf.txt $(CYCLE_ARGS) | tee $(RESULTS)/publish.log
	$(PYTHON) pipeline/quarantine_report.py out/real/*/aerodata.db --json $(RESULTS)/rejections.json
	$(PYTHON) pipeline/check_against_source.py out/real/*/aerodata.db $(LIVE) \
		--json $(RESULTS)/agreement.json
	$(AERODATA) parse-wx $(LIVE)/metar_day.txt --out out/real/metar_day.json \
		--quarantine $(RESULTS)/metar_day_rejections.jsonl 2>&1 | tee $(RESULTS)/metar_day.log

bench-real: build
	$(AERODATA) query bench --db out/real/*/aerodata.db --json $(RESULTS)/bench_real.json
	$(AERODATA) query bench --points 25000 --json $(RESULTS)/bench_synthetic.json

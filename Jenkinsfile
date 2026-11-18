pipeline {
    agent any

    options {
        timestamps()
        timeout(time: 60, unit: 'MINUTES')
        buildDiscarder(logRotator(numToKeepStr: '30'))
    }

    triggers {
        // Scheduled AIRAC-style cycle every night; gates stop a bad release.
        cron('H 2 * * *')
    }

    stages {
        stage('Checkout') {
            steps {
                checkout scm
                sh 'git rev-parse HEAD'
            }
        }

        stage('Build (C++)') {
            steps {
                sh 'cmake -S cpp -B build -DCMAKE_BUILD_TYPE=Release'
                sh 'cmake --build build -j'
            }
        }

        stage('Unit Test (ctest)') {
            steps {
                sh 'mkdir -p build/test-results'
                sh 'ctest --test-dir build --output-on-failure --output-junit build/test-results/ctest.xml'
            }
            post {
                always {
                    junit allowEmptyResults: true, testResults: 'build/test-results/ctest.xml'
                }
            }
        }

        stage('Python Tests') {
            steps {
                sh 'python3 -m venv .venv'
                sh '.venv/bin/pip install -r pipeline/requirements-dev.txt'
                sh '.venv/bin/python -m pytest pipeline/tests -q --junitxml=build/test-results/pytest.xml'
            }
            post {
                always {
                    junit allowEmptyResults: true, testResults: 'build/test-results/pytest.xml'
                }
            }
        }

        stage('Publish Cycle') {
            steps {
                sh 'rm -rf out/releases'
                sh '''
                    python3 pipeline/publish_cycle.py \
                      --aerodata build/aerodata \
                      --apt data/fixtures/nasr_apt.txt \
                      --nav data/fixtures/nasr_nav.txt \
                      --awy data/fixtures/nasr_awy.txt \
                      --metar data/fixtures/metar_cycle1.txt \
                      --taf data/fixtures/taf_cycle1.txt \
                      --cycle-id 2026-CYCLE-11 --effective-date 2026-10-29
                '''
                sh '''
                    python3 pipeline/publish_cycle.py \
                      --aerodata build/aerodata \
                      --apt data/fixtures/nasr_apt.txt \
                      --nav data/fixtures/nasr_nav.txt \
                      --awy data/fixtures/nasr_awy.txt \
                      --metar data/fixtures/metar_cycle2.txt \
                      --taf data/fixtures/taf_cycle2.txt \
                      --cycle-id 2026-CYCLE-12 --effective-date 2026-11-26 \
                      --allow-removals
                '''
            }
        }

        stage('Regression Gates') {
            steps {
                sh '''
                    python3 - <<'PY'
import json
for cycle in ("2026-CYCLE-11", "2026-CYCLE-12"):
    with open(f"out/releases/{cycle}/publish_status.json", encoding="utf-8") as handle:
        status = json.load(handle)
    assert status["status"] == "passed", status
    print(f"{cycle}: all gates passed")
PY
                '''
                // Prove the gate rejects a truncated airport feed (must exit 2).
                sh '''
                    head -10 data/fixtures/nasr_apt.txt > build/truncated_apt.txt
                    set +e
                    python3 pipeline/publish_cycle.py \
                      --aerodata build/aerodata \
                      --apt build/truncated_apt.txt \
                      --nav data/fixtures/nasr_nav.txt \
                      --awy data/fixtures/nasr_awy.txt \
                      --metar data/fixtures/metar_cycle2.txt \
                      --taf data/fixtures/taf_cycle2.txt \
                      --cycle-id 2026-CYCLE-13 --effective-date 2026-12-24 \
                      > build/gate_failure.log 2>&1
                    code=$?
                    set -e
                    test "$code" -eq 2
                    grep -q "GATE FAILURE: record-count regression in airports" build/gate_failure.log
                    rm -rf out/releases/2026-CYCLE-13
                    echo "negative gate check passed with exit code $code"
                '''
            }
        }

        stage('Service Build & Test') {
            steps {
                dir('service') {
                    sh './mvnw -B test'
                }
            }
            post {
                always {
                    junit allowEmptyResults: true,
                          testResults: 'service/target/surefire-reports/*.xml'
                }
            }
        }

        stage('Release Report') {
            steps {
                sh 'cat out/releases/2026-CYCLE-12/release_report.md'
                archiveArtifacts artifacts: 'out/releases/**/aerodata.db,out/releases/**/release_report.*,out/releases/**/publish_status.json',
                                 fingerprint: true,
                                 allowEmptyArchive: false
            }
        }
    }

    post {
        failure {
            echo 'AeroDataForge pipeline failed. A release was NOT published. Check the gate output above.'
        }
        success {
            echo 'AeroDataForge cycle passed all gates and the report was archived.'
        }
        always {
            cleanWs()
        }
    }
}

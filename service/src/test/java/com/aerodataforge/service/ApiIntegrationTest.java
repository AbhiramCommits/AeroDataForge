package com.aerodataforge.service;

import org.junit.jupiter.api.Test;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.autoconfigure.web.servlet.AutoConfigureMockMvc;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.http.MediaType;
import org.springframework.test.context.TestPropertySource;
import org.springframework.test.web.servlet.MockMvc;

import static org.hamcrest.Matchers.containsString;
import static org.hamcrest.Matchers.greaterThan;
import static org.hamcrest.Matchers.hasItem;
import static org.hamcrest.Matchers.hasSize;
import static org.hamcrest.Matchers.lessThan;
import static org.springframework.test.web.servlet.request.MockMvcRequestBuilders.get;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.content;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.jsonPath;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.status;

@SpringBootTest
@AutoConfigureMockMvc
@TestPropertySource(properties = "aerodata.releases-dir=src/test/resources/releases")
class ApiIntegrationTest {

    @Autowired
    private MockMvc mockMvc;

    @Test
    void listsReleasesNewestFirst() throws Exception {
        mockMvc.perform(get("/api/v1/releases"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$", hasSize(2)))
                .andExpect(jsonPath("$[0].cycleId").value("2026-CYCLE-12"))
                .andExpect(jsonPath("$[0].latest").value(true))
                .andExpect(jsonPath("$[1].cycleId").value("2026-CYCLE-11"))
                .andExpect(jsonPath("$[0].counts.metars").value(56));
    }

    @Test
    void returnsReleaseMetaAndCounts() throws Exception {
        mockMvc.perform(get("/api/v1/releases/2026-CYCLE-12"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.cycleId").value("2026-CYCLE-12"))
                .andExpect(jsonPath("$.effectiveDate").value("2026-11-26"))
                .andExpect(jsonPath("$.schemaVersion").value("1"))
                .andExpect(jsonPath("$.counts.airports").value(40))
                .andExpect(jsonPath("$.counts.metars").value(56))
                .andExpect(jsonPath("$.counts.quarantine").value(3))
                .andExpect(jsonPath("$.meta.cycle_id").value("2026-CYCLE-12"));
    }

    @Test
    void unknownReleaseReturnsProblemDetail() throws Exception {
        mockMvc.perform(get("/api/v1/releases/2026-CYCLE-99"))
                .andExpect(status().isNotFound())
                .andExpect(content().contentTypeCompatibleWith(MediaType.APPLICATION_PROBLEM_JSON))
                .andExpect(jsonPath("$.title").value("Not Found"))
                .andExpect(jsonPath("$.detail").value(containsString("2026-CYCLE-99")));
    }

    @Test
    void looksUpAirportByFaaOrIcao() throws Exception {
        mockMvc.perform(get("/api/v1/airports/KMSP"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.faaId").value("MSP"))
                .andExpect(jsonPath("$.icaoId").value("KMSP"))
                .andExpect(jsonPath("$.elevationFt").value(841))
                .andExpect(jsonPath("$.ctafMhz").value(118.7));
        mockMvc.perform(get("/api/v1/airports/MSP"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.icaoId").value("KMSP"));
    }

    @Test
    void unknownAirportReturns404() throws Exception {
        mockMvc.perform(get("/api/v1/airports/ZZZZ"))
                .andExpect(status().isNotFound())
                .andExpect(jsonPath("$.title").value("Not Found"))
                .andExpect(jsonPath("$.detail").value(containsString("ZZZZ")));
    }

    @Test
    void nearestAirportsAreOrderedWithDistances() throws Exception {
        mockMvc.perform(get("/api/v1/airports/nearest")
                        .param("lat", "44.86").param("lon", "-93.22").param("k", "3"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$", hasSize(3)))
                .andExpect(jsonPath("$[0].airport.faaId").value("MSP"))
                .andExpect(jsonPath("$[0].distanceNm", lessThan(2.0)))
                .andExpect(jsonPath("$[1].distanceNm", greaterThan(200.0)))
                .andExpect(jsonPath("$[0].distanceNm", lessThan(1.5)));
    }

    @Test
    void nearestUsesRequestedCycle() throws Exception {
        mockMvc.perform(get("/api/v1/airports/nearest")
                        .param("lat", "44.86").param("lon", "-93.22").param("k", "1")
                        .param("cycle", "2026-CYCLE-11"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$[0].airport.faaId").value("MSP"));
    }

    @Test
    void rejectsInvalidKAndCoordinates() throws Exception {
        mockMvc.perform(get("/api/v1/airports/nearest")
                        .param("lat", "44.86").param("lon", "-93.22").param("k", "0"))
                .andExpect(status().isBadRequest())
                .andExpect(jsonPath("$.title").value("Validation failed"))
                .andExpect(jsonPath("$.errors").isArray());
        mockMvc.perform(get("/api/v1/airports/nearest")
                        .param("lat", "999").param("lon", "-93.22"))
                .andExpect(status().isBadRequest())
                .andExpect(jsonPath("$.title").value("Validation failed"));
    }

    @Test
    void findsNavaidsInBoundingBox() throws Exception {
        mockMvc.perform(get("/api/v1/navaids").param("bbox", "-94,44,-92,46"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$[*].ident", hasItem("MSP")))
                .andExpect(jsonPath("$[*].ident", hasItem("GEP")));
    }

    @Test
    void rejectsMalformedOrInvertedBbox() throws Exception {
        mockMvc.perform(get("/api/v1/navaids").param("bbox", "-94,44,-92"))
                .andExpect(status().isBadRequest());
        mockMvc.perform(get("/api/v1/navaids").param("bbox", "-92,44,-94,46"))
                .andExpect(status().isBadRequest())
                .andExpect(jsonPath("$.title").value("Invalid query"));
    }

    @Test
    void returnsDecodedMetarWithFlightCategoryAndCycle() throws Exception {
        mockMvc.perform(get("/api/v1/wx/metar/KMSP"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.station").value("KMSP"))
                .andExpect(jsonPath("$.flightCategory").value("VFR"))
                .andExpect(jsonPath("$.windKt").value(15))
                .andExpect(jsonPath("$.gustKt").value(22))
                .andExpect(jsonPath("$.observationTime").value(containsString("2026-11-26")));
        mockMvc.perform(get("/api/v1/wx/metar/KMSP").param("cycle", "2026-CYCLE-11"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.observationTime").value(containsString("2026-10-29")));
    }

    @Test
    void returnsTafPeriodsAndHandlesMissingWeather() throws Exception {
        mockMvc.perform(get("/api/v1/wx/taf/KJFK"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.periods", hasSize(3)))
                .andExpect(jsonPath("$.periods[0].type").value("BASE"))
                .andExpect(jsonPath("$.periods[1].type").value("FM"));
        mockMvc.perform(get("/api/v1/wx/metar/KELP"))
                .andExpect(status().isNotFound());
    }

    @Test
    void servesStoredDiff() throws Exception {
        mockMvc.perform(get("/api/v1/diff").param("from", "2026-CYCLE-11").param("to", "2026-CYCLE-12"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.totals.modified").value(64))
                .andExpect(jsonPath("$.tables.metars.counts.added").value(3))
                .andExpect(jsonPath("$.tables.metars.counts.removed").value(1));
    }

    @Test
    void defaultsDiffRangeToLatestPair() throws Exception {
        mockMvc.perform(get("/api/v1/diff"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.from_cycle").value("2026-CYCLE-11"))
                .andExpect(jsonPath("$.to_cycle").value("2026-CYCLE-12"));
    }

    @Test
    void rejectsUnknownCycleAndBadCycleFormat() throws Exception {
        mockMvc.perform(get("/api/v1/airports/KMSP").param("cycle", "2026-CYCLE-99"))
                .andExpect(status().isNotFound());
        mockMvc.perform(get("/api/v1/airports/KMSP").param("cycle", "not-a-cycle"))
                .andExpect(status().isBadRequest());
    }

    @Test
    void actuatorHealthIsUp() throws Exception {
        mockMvc.perform(get("/actuator/health"))
                .andExpect(status().isOk())
                .andExpect(jsonPath("$.status").value("UP"));
    }
}

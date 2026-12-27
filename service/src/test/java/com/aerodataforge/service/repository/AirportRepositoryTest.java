package com.aerodataforge.service.repository;

import static org.assertj.core.api.Assertions.assertThat;
import static org.mockito.ArgumentMatchers.any;
import static org.mockito.Mockito.mock;
import static org.mockito.Mockito.when;

import java.nio.file.Path;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.jdbc.datasource.DriverManagerDataSource;

class AirportRepositoryTest {

    @TempDir
    Path directory;

    private AirportRepository repositoryWith(Object[]... airports) {
        JdbcTemplate jdbc = new JdbcTemplate(
                new DriverManagerDataSource("jdbc:sqlite:" + directory.resolve("release.db")));
        jdbc.execute("CREATE TABLE airports (id INTEGER PRIMARY KEY, faa_id TEXT, icao_id TEXT, "
                + "name TEXT, lat REAL, lon REAL, elevation_ft INTEGER, ownership TEXT, "
                + "ctaf_mhz REAL, runway_count INTEGER)");
        jdbc.execute("CREATE VIRTUAL TABLE airports_rtree "
                + "USING rtree(id, min_lat, max_lat, min_lon, max_lon)");
        for (int i = 0; i < airports.length; i++) {
            Object[] row = airports[i];
            jdbc.update("INSERT INTO airports(id, faa_id, name, lat, lon) VALUES (?, ?, ?, ?, ?)",
                    i + 1, row[0], row[0], row[1], row[2]);
            jdbc.update("INSERT INTO airports_rtree VALUES (?, ?, ?, ?, ?)",
                    i + 1, row[1], row[1], row[2], row[2]);
        }
        ReleaseCatalog catalog = mock(ReleaseCatalog.class);
        when(catalog.jdbc(any())).thenReturn(jdbc);
        return new AirportRepository(catalog);
    }

    @Test
    void findsTheNearestAirportAcrossTheDateLine() {
        AirportRepository repository = repositoryWith(
                new Object[] {"WEST", 52.0, 179.9}, new Object[] {"EAST", 52.0, -178.0});
        assertThat(repository.nearest("any", 52.0, -179.9, 1).get(0).airport().faaId())
                .isEqualTo("WEST");
    }

    @Test
    void searchBoxCoversTheWholeCircleAtHighLatitude() {
        // The circle reaches farther in longitude than radius / cos(latitude).
        double naive = 300.0 / (60.0 * Math.cos(Math.toRadians(70.0)));
        assertThat(AirportRepository.longitudeHalfWidth(70.0, 300.0)).isGreaterThan(naive);
        assertThat(AirportRepository.longitudeHalfWidth(89.0, 300.0)).isEqualTo(180.0);
    }
}

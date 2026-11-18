package com.aerodataforge.service.repository;

import com.aerodataforge.service.domain.CloudLayer;
import com.aerodataforge.service.domain.ForecastPeriod;
import com.aerodataforge.service.domain.Metar;
import com.aerodataforge.service.domain.Taf;
import com.fasterxml.jackson.core.type.TypeReference;
import com.fasterxml.jackson.databind.ObjectMapper;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.stereotype.Repository;

import java.io.IOException;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.util.List;
import java.util.Locale;
import java.util.Optional;

@Repository
public class WeatherRepository {

    private final ReleaseCatalog catalog;
    private final ObjectMapper objectMapper;

    public WeatherRepository(ReleaseCatalog catalog, ObjectMapper objectMapper) {
        this.catalog = catalog;
        this.objectMapper = objectMapper;
    }

    public Optional<Metar> findMetar(String cycleId, String station) {
        String sql = "SELECT station, observation_time, wind_dir_deg, wind_kt, gust_kt, "
                + "visibility_sm, clouds_json, temp_c, dewpoint_c, altimeter_inhg, "
                + "flight_category, raw_text FROM metars WHERE station = ? LIMIT 1";
        List<Metar> rows = catalog.jdbc(cycleId).query(sql,
                (rows1, rowNumber) -> mapMetar(rows1), station.toUpperCase(Locale.ROOT));
        return rows.stream().findFirst();
    }

    public Optional<Taf> findTaf(String cycleId, String station) {
        String sql = "SELECT station, valid_from, valid_to, periods_json, raw_text "
                + "FROM tafs WHERE station = ? LIMIT 1";
        List<Taf> rows = catalog.jdbc(cycleId).query(sql,
                (rows1, rowNumber) -> mapTaf(rows1), station.toUpperCase(Locale.ROOT));
        return rows.stream().findFirst();
    }

    private Metar mapMetar(ResultSet rows) throws SQLException {
        String rawText = rows.getString("raw_text");
        List<CloudLayer> clouds = readJson(rows.getString("clouds_json"),
                new TypeReference<List<CloudLayer>>() {
                });
        boolean cavok = rawText != null && rawText.matches(".*\\bCAVOK\\b.*");
        boolean auto = rawText != null && rawText.matches(".*\\bAUTO\\b.*");
        boolean skyClear = cavok || (rawText != null
                && rawText.matches(".*\\b(SKC|CLR|NSC|NCD)\\b.*"));
        Integer windDir = integer(rows, "wind_dir_deg");
        return new Metar(
                rows.getString("station"),
                rows.getString("observation_time"),
                windDir,
                windDir == null,
                integer(rows, "wind_kt"),
                integer(rows, "gust_kt"),
                decimal(rows, "visibility_sm"),
                clouds,
                skyClear,
                decimal(rows, "temp_c"),
                decimal(rows, "dewpoint_c"),
                decimal(rows, "altimeter_inhg"),
                rows.getString("flight_category"),
                cavok,
                auto,
                rawText);
    }

    private Taf mapTaf(ResultSet rows) throws SQLException {
        List<ForecastPeriod> periods = readJson(rows.getString("periods_json"),
                new TypeReference<List<ForecastPeriod>>() {
                });
        return new Taf(
                rows.getString("station"),
                null,
                rows.getString("valid_from"),
                rows.getString("valid_to"),
                periods,
                rows.getString("raw_text"));
    }

    private <T> List<T> readJson(String json, TypeReference<List<T>> type) {
        if (json == null || json.isBlank()) {
            return List.of();
        }
        try {
            return objectMapper.readValue(json, type);
        } catch (IOException exception) {
            throw new IllegalStateException("Corrupt JSON column in release database", exception);
        }
    }

    private static Integer integer(ResultSet rows, String column) throws SQLException {
        Number value = (Number) rows.getObject(column);
        return value == null ? null : value.intValue();
    }

    private static Double decimal(ResultSet rows, String column) throws SQLException {
        Number value = (Number) rows.getObject(column);
        return value == null ? null : value.doubleValue();
    }
}

package com.aerodataforge.service.repository;

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.stereotype.Repository;

import java.io.IOException;
import java.util.List;
import java.util.Optional;

@Repository
public class DiffRepository {

    private final ReleaseCatalog catalog;
    private final ObjectMapper objectMapper;

    public DiffRepository(ReleaseCatalog catalog, ObjectMapper objectMapper) {
        this.catalog = catalog;
        this.objectMapper = objectMapper;
    }

    public Optional<JsonNode> find(String toCycle, String fromCycle) {
        String sql = "SELECT json FROM release_diff WHERE from_cycle = ? AND to_cycle = ? "
                + "ORDER BY id DESC LIMIT 1";
        JdbcTemplate jdbc = catalog.jdbc(toCycle);
        List<String> rows = jdbc.query(sql,
                (resultSet, rowNumber) -> resultSet.getString(1), fromCycle, toCycle);
        if (rows.isEmpty()) {
            return Optional.empty();
        }
        try {
            return Optional.of(objectMapper.readTree(rows.get(0)));
        } catch (IOException exception) {
            throw new IllegalStateException("Corrupt release_diff JSON", exception);
        }
    }
}

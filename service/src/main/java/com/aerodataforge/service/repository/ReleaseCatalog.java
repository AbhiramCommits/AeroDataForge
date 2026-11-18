package com.aerodataforge.service.repository;

import com.aerodataforge.service.config.AerodataProperties;
import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.error.ReleaseNotFoundException;
import com.fasterxml.jackson.core.type.TypeReference;
import com.fasterxml.jackson.databind.ObjectMapper;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.stereotype.Component;
import org.sqlite.SQLiteDataSource;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.sql.Statement;
import java.time.LocalDate;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.concurrent.ConcurrentHashMap;
import java.util.stream.Stream;

/**
 * Discovers published release databases and owns their read-only JDBC templates.
 * The release directory is scanned once at startup; releases are immutable files.
 */
@Component
public class ReleaseCatalog {

    private static final Logger log = LoggerFactory.getLogger(ReleaseCatalog.class);

    private final Path releasesDir;
    private final ObjectMapper objectMapper;
    private final Map<String, ReleaseInfo> releases = new LinkedHashMap<>();
    private final Map<String, JdbcTemplate> templates = new ConcurrentHashMap<>();

    public ReleaseCatalog(AerodataProperties properties, ObjectMapper objectMapper) {
        this.releasesDir = properties.releasesDir().toAbsolutePath().normalize();
        this.objectMapper = objectMapper;
        scan();
    }

    private void scan() {
        if (!Files.isDirectory(releasesDir)) {
            log.warn("Release directory does not exist: {}", releasesDir);
            return;
        }
        try (Stream<Path> entries = Files.list(releasesDir)) {
            entries.filter(Files::isDirectory)
                    .map(directory -> directory.resolve("aerodata.db"))
                    .filter(Files::isRegularFile)
                    .sorted()
                    .forEach(this::load);
        } catch (IOException exception) {
            log.error("Cannot scan release directory {}", releasesDir, exception);
        }
        log.info("Loaded {} release cycle(s) from {}", releases.size(), releasesDir);
    }

    private void load(Path database) {
        try {
            Map<String, String> meta = readMeta(database);
            String cycleId = meta.get("cycle_id");
            if (cycleId == null || cycleId.isBlank()) {
                log.warn("Skipping release without cycle_id: {}", database);
                return;
            }
            Map<String, Object> counts = parseJson(meta.get("counts"));
            ReleaseInfo info = new ReleaseInfo(
                    cycleId,
                    LocalDate.parse(meta.get("effective_date")),
                    meta.get("schema_version"),
                    meta.get("generated_at"),
                    meta.get("quarantine_rate"),
                    meta.getOrDefault("prior_cycle", ""),
                    database,
                    counts,
                    Map.copyOf(meta));
            releases.put(cycleId, info);
        } catch (Exception exception) {
            log.warn("Skipping unreadable release database {}: {}", database, exception.getMessage());
        }
    }

    private Map<String, String> readMeta(Path database) throws SQLException {
        Map<String, String> meta = new LinkedHashMap<>();
        try (Connection connection = DriverManager.getConnection(databaseUrl(database));
             Statement statement = connection.createStatement();
             ResultSet rows = statement.executeQuery("SELECT key, value FROM release_meta")) {
            while (rows.next()) {
                meta.put(rows.getString(1), rows.getString(2));
            }
        }
        return meta;
    }

    private Map<String, Object> parseJson(String json) throws IOException {
        if (json == null || json.isBlank()) {
            return Map.of();
        }
        return objectMapper.readValue(json, new TypeReference<>() {
        });
    }

    private String databaseUrl(Path database) {
        return "jdbc:sqlite:" + database.toAbsolutePath();
    }

    /** All releases, newest effective date first. */
    public List<ReleaseInfo> releases() {
        List<ReleaseInfo> sorted = new ArrayList<>(releases.values());
        sorted.sort(Comparator.comparing(ReleaseInfo::effectiveDate).reversed());
        return List.copyOf(sorted);
    }

    public Optional<ReleaseInfo> find(String cycleId) {
        return Optional.ofNullable(releases.get(cycleId));
    }

    public ReleaseInfo require(String cycleId) {
        ReleaseInfo info = releases.get(cycleId);
        if (info == null) {
            throw new ReleaseNotFoundException(cycleId);
        }
        return info;
    }

    public ReleaseInfo latest() {
        return releases().stream().findFirst()
                .orElseThrow(() -> new ReleaseNotFoundException("(no published releases)"));
    }

    public ReleaseInfo resolve(String requestedCycleId) {
        if (requestedCycleId == null || requestedCycleId.isBlank()) {
            return latest();
        }
        return require(requestedCycleId);
    }

    public Optional<ReleaseInfo> previous(ReleaseInfo current) {
        return releases().stream()
                .filter(candidate -> candidate.effectiveDate().isBefore(current.effectiveDate()))
                .max(Comparator.comparing(ReleaseInfo::effectiveDate));
    }

    public JdbcTemplate jdbc(String cycleId) {
        require(cycleId);
        return templates.computeIfAbsent(cycleId, key -> {
            ReleaseInfo info = require(key);
            SQLiteDataSource dataSource = new SQLiteDataSource();
            dataSource.setUrl(databaseUrl(info.database()));
            JdbcTemplate template = new JdbcTemplate(dataSource);
            template.setQueryTimeout(10);
            return template;
        });
    }
}

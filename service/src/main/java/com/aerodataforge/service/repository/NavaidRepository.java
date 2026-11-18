package com.aerodataforge.service.repository;

import com.aerodataforge.service.domain.Navaid;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.jdbc.core.RowMapper;
import org.springframework.stereotype.Repository;

import java.sql.ResultSet;
import java.sql.SQLException;
import java.util.List;

@Repository
public class NavaidRepository {

    private static final String SELECT_COLUMNS =
            "n.id, n.ident, n.type, n.lat, n.lon, n.frequency_khz, n.magnetic_variation_deg";

    private final ReleaseCatalog catalog;
    private final RowMapper<Navaid> mapper = NavaidRepository::mapNavaid;

    public NavaidRepository(ReleaseCatalog catalog) {
        this.catalog = catalog;
    }

    /** Bbox order is minLon, minLat, maxLon, maxLat; callers validate the ranges. */
    public List<Navaid> findInBoundingBox(String cycleId, double minLon, double minLat,
                                          double maxLon, double maxLat) {
        String sql = "SELECT " + SELECT_COLUMNS + " FROM navaids n "
                + "JOIN navaids_rtree r ON n.id = r.id "
                + "WHERE r.max_lat >= ? AND r.min_lat <= ? "
                + "AND r.max_lon >= ? AND r.min_lon <= ? "
                + "ORDER BY n.ident";
        JdbcTemplate jdbc = catalog.jdbc(cycleId);
        return jdbc.query(sql, mapper, minLat, maxLat, minLon, maxLon);
    }

    static Navaid mapNavaid(ResultSet rows, int rowNumber) throws SQLException {
        Number frequency = (Number) rows.getObject("frequency_khz");
        Number variation = (Number) rows.getObject("magnetic_variation_deg");
        return new Navaid(
                rows.getLong("id"),
                rows.getString("ident"),
                rows.getString("type"),
                rows.getDouble("lat"),
                rows.getDouble("lon"),
                frequency == null ? null : frequency.intValue(),
                variation == null ? null : variation.doubleValue());
    }
}

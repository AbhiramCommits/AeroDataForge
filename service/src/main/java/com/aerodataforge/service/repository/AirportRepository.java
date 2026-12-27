package com.aerodataforge.service.repository;

import com.aerodataforge.service.domain.Airport;
import com.aerodataforge.service.domain.NearbyAirport;
import com.aerodataforge.service.service.Geo;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.jdbc.core.RowMapper;
import org.springframework.stereotype.Repository;

import java.sql.ResultSet;
import java.sql.SQLException;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.Optional;

@Repository
public class AirportRepository {

    private static final String SELECT_COLUMNS =
            "a.id, a.faa_id, a.icao_id, a.name, a.lat, a.lon, a.elevation_ft, "
                    + "a.ownership, a.ctaf_mhz, a.runway_count";
    private static final double NM_PER_DEGREE = 60.0;

    private final ReleaseCatalog catalog;
    private final RowMapper<Airport> mapper = AirportRepository::mapAirport;

    public AirportRepository(ReleaseCatalog catalog) {
        this.catalog = catalog;
    }

    public Optional<Airport> findByIdent(String cycleId, String ident) {
        String normalized = ident.toUpperCase(Locale.ROOT);
        String sql = "SELECT " + SELECT_COLUMNS + " FROM airports a "
                + "WHERE a.faa_id = ? OR a.icao_id = ? LIMIT 1";
        List<Airport> rows = catalog.jdbc(cycleId).query(sql, mapper, normalized, normalized);
        return rows.stream().findFirst();
    }

    /**
     * k nearest airports via the SQLite R-tree: expand a bounding box until the
     * k-th exact great-circle distance is inside the box, then return the sort.
     */
    public List<NearbyAirport> nearest(String cycleId, double lat, double lon, int k) {
        JdbcTemplate jdbc = catalog.jdbc(cycleId);
        double radiusNm = 5.0;
        List<Airport> candidates = List.of();
        for (int attempt = 0; attempt < 40; attempt++) {
            double dlat = radiusNm / NM_PER_DEGREE;
            double dlon = longitudeHalfWidth(lat, radiusNm);
            double west = lon - dlon;
            double east = lon + dlon;
            String sql = "SELECT " + SELECT_COLUMNS + " FROM airports a "
                    + "JOIN airports_rtree r ON a.id = r.id "
                    + "WHERE r.max_lat >= ? AND r.min_lat <= ? "
                    // The shifted ranges cover a box that crosses the date line.
                    + "AND ((r.max_lon >= ? AND r.min_lon <= ?) "
                    + "OR r.max_lon >= ? OR r.min_lon <= ?)";
            candidates = jdbc.query(sql, mapper,
                    Math.max(-90.0, lat - dlat), Math.min(90.0, lat + dlat),
                    west, east, west + 360.0, east - 360.0);
            if (candidates.size() >= k) {
                List<NearbyAirport> sorted = toNearby(candidates, lat, lon);
                if (sorted.get(k - 1).distanceNm() <= radiusNm) {
                    return sorted.subList(0, k);
                }
            }
            radiusNm *= 2.0;
        }
        List<NearbyAirport> sorted = toNearby(candidates, lat, lon);
        return sorted.size() > k ? sorted.subList(0, k) : sorted;
    }

    /**
     * Half-width in degrees of longitude of the box holding every point within the
     * radius. The widest part of the circle is poleward of the query, so dividing by
     * the cosine of the query latitude gives a box that is too narrow in Alaska.
     */
    static double longitudeHalfWidth(double lat, double radiusNm) {
        double angular = Math.toRadians(radiusNm / NM_PER_DEGREE);
        double ratio = Math.sin(Math.min(angular, Math.PI / 2))
                / Math.max(1e-12, Math.cos(Math.toRadians(lat)));
        return angular >= Math.PI / 2 || ratio >= 1.0 ? 180.0 : Math.toDegrees(Math.asin(ratio));
    }

    private List<NearbyAirport> toNearby(List<Airport> airports, double lat, double lon) {
        List<NearbyAirport> results = new ArrayList<>(airports.size());
        for (Airport airport : airports) {
            double distance = Geo.haversineNm(lat, lon, airport.lat(), airport.lon());
            double bearing = Geo.initialBearingDeg(lat, lon, airport.lat(), airport.lon());
            results.add(new NearbyAirport(airport, distance, bearing));
        }
        results.sort(Comparator.comparingDouble(NearbyAirport::distanceNm)
                .thenComparingLong(nearby -> nearby.airport().id()));
        return results;
    }

    private static Integer integer(ResultSet rows, String column) throws SQLException {
        Number value = (Number) rows.getObject(column);
        return value == null ? null : value.intValue();
    }

    private static Double decimal(ResultSet rows, String column) throws SQLException {
        Number value = (Number) rows.getObject(column);
        return value == null ? null : value.doubleValue();
    }

    static Airport mapAirport(ResultSet rows, int rowNumber) throws SQLException {
        return new Airport(
                rows.getLong("id"),
                rows.getString("faa_id"),
                rows.getString("icao_id"),
                rows.getString("name"),
                rows.getDouble("lat"),
                rows.getDouble("lon"),
                integer(rows, "elevation_ft"),
                rows.getString("ownership"),
                decimal(rows, "ctaf_mhz"),
                integer(rows, "runway_count"));
    }
}

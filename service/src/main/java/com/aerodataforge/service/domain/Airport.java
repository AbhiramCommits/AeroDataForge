package com.aerodataforge.service.domain;

public record Airport(
        long id,
        String faaId,
        String icaoId,
        String name,
        double lat,
        double lon,
        Integer elevationFt,
        String ownership,
        Double ctafMhz,
        Integer runwayCount) {
}

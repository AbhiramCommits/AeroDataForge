package com.aerodataforge.service.dto;

public record AirportDto(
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

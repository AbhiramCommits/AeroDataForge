package com.aerodataforge.service.dto;

public record NavaidDto(
        String ident,
        String type,
        double lat,
        double lon,
        Integer frequencyKhz,
        Double magneticVariationDeg) {
}

package com.aerodataforge.service.domain;

public record Navaid(
        long id,
        String ident,
        String type,
        double lat,
        double lon,
        Integer frequencyKhz,
        Double magneticVariationDeg) {
}

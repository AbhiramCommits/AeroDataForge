package com.aerodataforge.service.dto;

public record NearbyAirportDto(AirportDto airport, double distanceNm, double bearingDeg) {
}

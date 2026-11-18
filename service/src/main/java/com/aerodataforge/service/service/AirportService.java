package com.aerodataforge.service.service;

import com.aerodataforge.service.domain.Airport;
import com.aerodataforge.service.domain.NearbyAirport;
import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.dto.AirportDto;
import com.aerodataforge.service.dto.NearbyAirportDto;
import com.aerodataforge.service.error.RecordNotFoundException;
import com.aerodataforge.service.repository.AirportRepository;
import org.springframework.stereotype.Service;

import java.util.List;

@Service
public class AirportService {

    private final AirportRepository airportRepository;
    private final ReleaseService releaseService;

    public AirportService(AirportRepository airportRepository, ReleaseService releaseService) {
        this.airportRepository = airportRepository;
        this.releaseService = releaseService;
    }

    public AirportDto get(String cycle, String ident) {
        ReleaseInfo release = releaseService.resolve(cycle);
        Airport airport = airportRepository.findByIdent(release.cycleId(), ident)
                .orElseThrow(() -> new RecordNotFoundException(
                        "Airport not found in " + release.cycleId() + ": " + ident));
        return toDto(airport);
    }

    public List<NearbyAirportDto> nearest(String cycle, double lat, double lon, int k) {
        ReleaseInfo release = releaseService.resolve(cycle);
        return airportRepository.nearest(release.cycleId(), lat, lon, k).stream()
                .map(AirportService::toDto)
                .toList();
    }

    private static NearbyAirportDto toDto(NearbyAirport nearby) {
        return new NearbyAirportDto(toDto(nearby.airport()), nearby.distanceNm(),
                nearby.bearingDeg());
    }

    private static AirportDto toDto(Airport airport) {
        return new AirportDto(
                airport.faaId(),
                airport.icaoId(),
                airport.name(),
                airport.lat(),
                airport.lon(),
                airport.elevationFt(),
                airport.ownership(),
                airport.ctafMhz(),
                airport.runwayCount());
    }
}

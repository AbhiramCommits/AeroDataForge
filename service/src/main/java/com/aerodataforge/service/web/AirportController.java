package com.aerodataforge.service.web;

import com.aerodataforge.service.dto.AirportDto;
import com.aerodataforge.service.dto.NearbyAirportDto;
import com.aerodataforge.service.service.AirportService;
import io.swagger.v3.oas.annotations.Operation;
import jakarta.validation.constraints.DecimalMax;
import jakarta.validation.constraints.DecimalMin;
import jakarta.validation.constraints.Max;
import jakarta.validation.constraints.Min;
import jakarta.validation.constraints.Pattern;
import org.springframework.validation.annotation.Validated;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;

import java.util.List;

@RestController
@RequestMapping("/api/v1/airports")
@Validated
public class AirportController {

    private static final String CYCLE_PATTERN = "^[0-9]{4}-CYCLE-[0-9]{2}$";

    private final AirportService airportService;

    public AirportController(AirportService airportService) {
        this.airportService = airportService;
    }

    @GetMapping("/nearest")
    @Operation(summary = "k nearest airports using the SQLite R-tree, with distance in NM")
    public List<NearbyAirportDto> nearest(
            @RequestParam @DecimalMin("-90.0") @DecimalMax("90.0") double lat,
            @RequestParam @DecimalMin("-180.0") @DecimalMax("180.0") double lon,
            @RequestParam(defaultValue = "5") @Min(1) @Max(100) int k,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String cycle) {
        return airportService.nearest(cycle, lat, lon, k);
    }

    @GetMapping("/{ident}")
    @Operation(summary = "Look up an airport by FAA or ICAO identifier")
    public AirportDto get(
            @PathVariable @Pattern(regexp = "^[A-Za-z0-9]{3,5}$") String ident,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String cycle) {
        return airportService.get(cycle, ident);
    }
}

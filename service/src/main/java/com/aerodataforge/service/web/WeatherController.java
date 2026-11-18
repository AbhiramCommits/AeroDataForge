package com.aerodataforge.service.web;

import com.aerodataforge.service.dto.MetarDto;
import com.aerodataforge.service.dto.TafDto;
import com.aerodataforge.service.service.WeatherService;
import io.swagger.v3.oas.annotations.Operation;
import jakarta.validation.constraints.Pattern;
import org.springframework.validation.annotation.Validated;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;

@RestController
@RequestMapping("/api/v1/wx")
@Validated
public class WeatherController {

    private static final String CYCLE_PATTERN = "^[0-9]{4}-CYCLE-[0-9]{2}$";

    private final WeatherService weatherService;

    public WeatherController(WeatherService weatherService) {
        this.weatherService = weatherService;
    }

    @GetMapping("/metar/{station}")
    @Operation(summary = "Decoded METAR for a station, including flight category")
    public MetarDto metar(
            @PathVariable @Pattern(regexp = "^[A-Za-z0-9]{3,5}$") String station,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String cycle) {
        return weatherService.metar(cycle, station);
    }

    @GetMapping("/taf/{station}")
    @Operation(summary = "Decoded TAF forecast periods for a station")
    public TafDto taf(
            @PathVariable @Pattern(regexp = "^[A-Za-z0-9]{3,5}$") String station,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String cycle) {
        return weatherService.taf(cycle, station);
    }
}

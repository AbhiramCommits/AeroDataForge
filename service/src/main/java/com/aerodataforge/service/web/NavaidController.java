package com.aerodataforge.service.web;

import com.aerodataforge.service.dto.NavaidDto;
import com.aerodataforge.service.service.NavaidService;
import io.swagger.v3.oas.annotations.Operation;
import jakarta.validation.constraints.Pattern;
import org.springframework.validation.annotation.Validated;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;

import java.util.List;

@RestController
@RequestMapping("/api/v1/navaids")
@Validated
public class NavaidController {

    private static final String CYCLE_PATTERN = "^[0-9]{4}-CYCLE-[0-9]{2}$";
    private static final String BBOX_PATTERN =
            "^-?[0-9]+(\\.[0-9]+)?,-?[0-9]+(\\.[0-9]+)?,-?[0-9]+(\\.[0-9]+)?,-?[0-9]+(\\.[0-9]+)?$";

    private final NavaidService navaidService;

    public NavaidController(NavaidService navaidService) {
        this.navaidService = navaidService;
    }

    @GetMapping
    @Operation(summary = "Navaids intersecting a bbox (minLon,minLat,maxLon,maxLat)")
    public List<NavaidDto> inBoundingBox(
            @RequestParam @Pattern(regexp = BBOX_PATTERN) String bbox,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String cycle) {
        return navaidService.inBoundingBox(cycle, bbox);
    }
}

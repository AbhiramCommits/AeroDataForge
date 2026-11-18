package com.aerodataforge.service.web;

import com.aerodataforge.service.dto.ReleaseDetailDto;
import com.aerodataforge.service.dto.ReleaseDto;
import com.aerodataforge.service.service.ReleaseService;
import io.swagger.v3.oas.annotations.Operation;
import jakarta.validation.constraints.Pattern;
import org.springframework.validation.annotation.Validated;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;

import java.util.List;

@RestController
@RequestMapping("/api/v1/releases")
@Validated
public class ReleaseController {

    private final ReleaseService releaseService;

    public ReleaseController(ReleaseService releaseService) {
        this.releaseService = releaseService;
    }

    @GetMapping
    @Operation(summary = "List published release cycles, newest first")
    public List<ReleaseDto> list() {
        return releaseService.list();
    }

    @GetMapping("/{cycleId}")
    @Operation(summary = "Release metadata and table counts for one cycle")
    public ReleaseDetailDto get(
            @PathVariable @Pattern(regexp = "^[0-9]{4}-CYCLE-[0-9]{2}$") String cycleId) {
        return releaseService.get(cycleId);
    }
}

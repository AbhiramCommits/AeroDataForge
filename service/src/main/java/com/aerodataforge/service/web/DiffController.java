package com.aerodataforge.service.web;

import com.aerodataforge.service.service.DiffService;
import com.fasterxml.jackson.databind.JsonNode;
import io.swagger.v3.oas.annotations.Operation;
import jakarta.validation.constraints.Pattern;
import org.springframework.validation.annotation.Validated;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;

@RestController
@RequestMapping("/api/v1/diff")
@Validated
public class DiffController {

    private static final String CYCLE_PATTERN = "^[0-9]{4}-CYCLE-[0-9]{2}$";

    private final DiffService diffService;

    public DiffController(DiffService diffService) {
        this.diffService = diffService;
    }

    @GetMapping
    @Operation(summary = "Stored release diff between two cycles")
    public JsonNode diff(
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String from,
            @RequestParam(required = false) @Pattern(regexp = CYCLE_PATTERN) String to) {
        return diffService.diff(from, to);
    }
}

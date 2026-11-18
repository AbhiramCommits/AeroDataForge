package com.aerodataforge.service.dto;

import java.util.Map;

public record ReleaseDto(
        String cycleId,
        String effectiveDate,
        String schemaVersion,
        String generatedAt,
        String quarantineRate,
        String priorCycle,
        Map<String, Object> counts,
        boolean latest) {
}

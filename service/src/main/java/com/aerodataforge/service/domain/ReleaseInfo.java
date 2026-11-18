package com.aerodataforge.service.domain;

import java.nio.file.Path;
import java.time.LocalDate;
import java.util.Map;

public record ReleaseInfo(
        String cycleId,
        LocalDate effectiveDate,
        String schemaVersion,
        String generatedAt,
        String quarantineRate,
        String priorCycle,
        Path database,
        Map<String, Object> counts,
        Map<String, String> meta) {

    public boolean isAtLeast(ReleaseInfo other) {
        return !effectiveDate.isBefore(other.effectiveDate);
    }
}

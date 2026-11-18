package com.aerodataforge.service.domain;

import java.util.List;

public record Taf(
        String station,
        String issueTime,
        String validFrom,
        String validTo,
        List<ForecastPeriod> periods,
        String rawText) {
}

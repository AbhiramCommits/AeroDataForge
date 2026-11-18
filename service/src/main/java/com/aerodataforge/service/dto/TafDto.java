package com.aerodataforge.service.dto;

import java.util.List;

public record TafDto(
        String station,
        String validFrom,
        String validTo,
        List<ForecastPeriodDto> periods,
        String rawText) {
}

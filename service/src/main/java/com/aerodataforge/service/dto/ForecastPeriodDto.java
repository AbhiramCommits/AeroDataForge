package com.aerodataforge.service.dto;

import java.util.List;

public record ForecastPeriodDto(
        String type,
        String from,
        String to,
        Integer windDirDeg,
        boolean windVariable,
        Integer windKt,
        Integer gustKt,
        Double visibilitySm,
        List<CloudLayerDto> clouds,
        boolean skyClear) {
}

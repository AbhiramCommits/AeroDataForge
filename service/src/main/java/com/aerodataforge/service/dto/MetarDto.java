package com.aerodataforge.service.dto;

import java.util.List;

public record MetarDto(
        String station,
        String observationTime,
        Integer windDirDeg,
        boolean windVariable,
        Integer windKt,
        Integer gustKt,
        Double visibilitySm,
        List<CloudLayerDto> clouds,
        boolean skyClear,
        Double tempC,
        Double dewpointC,
        Double altimeterInhg,
        String flightCategory,
        boolean cavok,
        boolean auto,
        String rawText) {
}

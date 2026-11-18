package com.aerodataforge.service.domain;

import java.util.List;

public record Metar(
        String station,
        String observationTime,
        Integer windDirDeg,
        boolean windVariable,
        Integer windKt,
        Integer gustKt,
        Double visibilitySm,
        List<CloudLayer> clouds,
        boolean skyClear,
        Double tempC,
        Double dewpointC,
        Double altimeterInhg,
        String flightCategory,
        boolean cavok,
        boolean autoReport,
        String rawText) {
}

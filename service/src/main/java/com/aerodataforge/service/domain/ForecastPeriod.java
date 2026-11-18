package com.aerodataforge.service.domain;

import com.fasterxml.jackson.annotation.JsonProperty;

import java.util.List;

public record ForecastPeriod(
        String type,
        String from,
        String to,
        @JsonProperty("wind_dir_deg") Integer windDirDeg,
        @JsonProperty("wind_variable") boolean windVariable,
        @JsonProperty("wind_kt") Integer windKt,
        @JsonProperty("gust_kt") Integer gustKt,
        @JsonProperty("visibility_sm") Double visibilitySm,
        List<CloudLayer> clouds,
        @JsonProperty("sky_clear") boolean skyClear) {
}

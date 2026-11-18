package com.aerodataforge.service.domain;

import com.fasterxml.jackson.annotation.JsonProperty;

public record CloudLayer(
        String cover,
        @JsonProperty("base_ft") int baseFt) {
}

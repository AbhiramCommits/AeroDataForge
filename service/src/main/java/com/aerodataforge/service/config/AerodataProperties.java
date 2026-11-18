package com.aerodataforge.service.config;

import org.springframework.boot.context.properties.ConfigurationProperties;

import java.nio.file.Path;

@ConfigurationProperties(prefix = "aerodata")
public record AerodataProperties(Path releasesDir) {

    public AerodataProperties {
        if (releasesDir == null) {
            releasesDir = Path.of("../out/releases");
        }
    }
}

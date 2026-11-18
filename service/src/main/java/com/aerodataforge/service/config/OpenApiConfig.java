package com.aerodataforge.service.config;

import io.swagger.v3.oas.models.OpenAPI;
import io.swagger.v3.oas.models.info.Info;
import io.swagger.v3.oas.models.info.License;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;

@Configuration
public class OpenApiConfig {

    @Bean
    public OpenAPI aerodataOpenApi() {
        return new OpenAPI().info(new Info()
                .title("AeroDataForge Release API")
                .version("1.0")
                .description("Versioned aeronautical and weather release data, served from "
                        + "AIRAC-style SQLite release databases.")
                .license(new License().name("MIT")));
    }
}

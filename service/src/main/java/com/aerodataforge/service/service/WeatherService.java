package com.aerodataforge.service.service;

import com.aerodataforge.service.domain.CloudLayer;
import com.aerodataforge.service.domain.ForecastPeriod;
import com.aerodataforge.service.domain.Metar;
import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.domain.Taf;
import com.aerodataforge.service.dto.CloudLayerDto;
import com.aerodataforge.service.dto.ForecastPeriodDto;
import com.aerodataforge.service.dto.MetarDto;
import com.aerodataforge.service.dto.TafDto;
import com.aerodataforge.service.error.RecordNotFoundException;
import com.aerodataforge.service.repository.WeatherRepository;
import org.springframework.stereotype.Service;

import java.util.List;

@Service
public class WeatherService {

    private final WeatherRepository weatherRepository;
    private final ReleaseService releaseService;

    public WeatherService(WeatherRepository weatherRepository, ReleaseService releaseService) {
        this.weatherRepository = weatherRepository;
        this.releaseService = releaseService;
    }

    public MetarDto metar(String cycle, String station) {
        ReleaseInfo release = releaseService.resolve(cycle);
        Metar metar = weatherRepository.findMetar(release.cycleId(), station)
                .orElseThrow(() -> new RecordNotFoundException(
                        "METAR not found in " + release.cycleId() + ": " + station));
        return toDto(metar);
    }

    public TafDto taf(String cycle, String station) {
        ReleaseInfo release = releaseService.resolve(cycle);
        Taf taf = weatherRepository.findTaf(release.cycleId(), station)
                .orElseThrow(() -> new RecordNotFoundException(
                        "TAF not found in " + release.cycleId() + ": " + station));
        return toDto(taf);
    }

    private static MetarDto toDto(Metar metar) {
        return new MetarDto(
                metar.station(),
                metar.observationTime(),
                metar.windDirDeg(),
                metar.windVariable(),
                metar.windKt(),
                metar.gustKt(),
                metar.visibilitySm(),
                metar.clouds().stream().map(WeatherService::toDto).toList(),
                metar.skyClear(),
                metar.tempC(),
                metar.dewpointC(),
                metar.altimeterInhg(),
                metar.flightCategory(),
                metar.cavok(),
                metar.autoReport(),
                metar.rawText());
    }

    private static TafDto toDto(Taf taf) {
        return new TafDto(
                taf.station(),
                taf.validFrom(),
                taf.validTo(),
                taf.periods().stream().map(WeatherService::toDto).toList(),
                taf.rawText());
    }

    private static ForecastPeriodDto toDto(ForecastPeriod period) {
        return new ForecastPeriodDto(
                period.type(),
                period.from(),
                period.to(),
                period.windDirDeg(),
                period.windVariable(),
                period.windKt(),
                period.gustKt(),
                period.visibilitySm(),
                period.clouds().stream().map(WeatherService::toDto).toList(),
                period.skyClear());
    }

    private static CloudLayerDto toDto(CloudLayer layer) {
        return new CloudLayerDto(layer.cover(), layer.baseFt());
    }
}

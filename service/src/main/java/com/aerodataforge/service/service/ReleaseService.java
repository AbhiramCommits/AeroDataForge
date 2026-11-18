package com.aerodataforge.service.service;

import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.dto.ReleaseDetailDto;
import com.aerodataforge.service.dto.ReleaseDto;
import com.aerodataforge.service.repository.ReleaseCatalog;
import org.springframework.stereotype.Service;

import java.util.List;

@Service
public class ReleaseService {

    private final ReleaseCatalog catalog;

    public ReleaseService(ReleaseCatalog catalog) {
        this.catalog = catalog;
    }

    public List<ReleaseDto> list() {
        String latest = catalog.latest().cycleId();
        return catalog.releases().stream()
                .map(info -> toDto(info, latest))
                .toList();
    }

    public ReleaseDetailDto get(String cycleId) {
        ReleaseInfo info = catalog.require(cycleId);
        return new ReleaseDetailDto(
                info.cycleId(),
                info.effectiveDate().toString(),
                info.schemaVersion(),
                info.generatedAt(),
                info.quarantineRate(),
                info.priorCycle(),
                info.counts(),
                info.meta(),
                info.cycleId().equals(catalog.latest().cycleId()));
    }

    public ReleaseInfo resolve(String cycleId) {
        return catalog.resolve(cycleId);
    }

    private ReleaseDto toDto(ReleaseInfo info, String latestCycle) {
        return new ReleaseDto(
                info.cycleId(),
                info.effectiveDate().toString(),
                info.schemaVersion(),
                info.generatedAt(),
                info.quarantineRate(),
                info.priorCycle(),
                info.counts(),
                info.cycleId().equals(latestCycle));
    }
}

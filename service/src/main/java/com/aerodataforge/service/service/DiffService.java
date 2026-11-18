package com.aerodataforge.service.service;

import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.error.InvalidQueryException;
import com.aerodataforge.service.error.RecordNotFoundException;
import com.aerodataforge.service.repository.DiffRepository;
import com.aerodataforge.service.repository.ReleaseCatalog;
import com.fasterxml.jackson.databind.JsonNode;
import org.springframework.stereotype.Service;

@Service
public class DiffService {

    private final ReleaseCatalog catalog;
    private final DiffRepository diffRepository;

    public DiffService(ReleaseCatalog catalog, DiffRepository diffRepository) {
        this.catalog = catalog;
        this.diffRepository = diffRepository;
    }

    public JsonNode diff(String fromCycle, String toCycle) {
        ReleaseInfo to = catalog.resolve(toCycle);
        ReleaseInfo from;
        if (fromCycle == null || fromCycle.isBlank()) {
            if (to.priorCycle() != null && !to.priorCycle().isBlank()) {
                from = catalog.require(to.priorCycle());
            } else {
                from = catalog.previous(to).orElseThrow(() -> new RecordNotFoundException(
                        "No prior release exists for " + to.cycleId()));
            }
        } else {
            from = catalog.require(fromCycle);
        }
        if (from.effectiveDate().isAfter(to.effectiveDate())) {
            throw new InvalidQueryException("from cycle " + from.cycleId()
                    + " is newer than to cycle " + to.cycleId());
        }
        return diffRepository.find(to.cycleId(), from.cycleId())
                .orElseThrow(() -> new RecordNotFoundException(
                        "Stored diff not found for " + from.cycleId() + " -> " + to.cycleId()));
    }
}

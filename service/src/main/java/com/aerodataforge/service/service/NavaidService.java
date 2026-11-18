package com.aerodataforge.service.service;

import com.aerodataforge.service.domain.Navaid;
import com.aerodataforge.service.domain.ReleaseInfo;
import com.aerodataforge.service.dto.NavaidDto;
import com.aerodataforge.service.error.InvalidQueryException;
import com.aerodataforge.service.repository.NavaidRepository;
import org.springframework.stereotype.Service;

import java.util.List;

@Service
public class NavaidService {

    private final NavaidRepository navaidRepository;
    private final ReleaseService releaseService;

    public NavaidService(NavaidRepository navaidRepository, ReleaseService releaseService) {
        this.navaidRepository = navaidRepository;
        this.releaseService = releaseService;
    }

    public List<NavaidDto> inBoundingBox(String cycle, String bbox) {
        BoundingBox box = BoundingBox.parse(bbox);
        ReleaseInfo release = releaseService.resolve(cycle);
        return navaidRepository.findInBoundingBox(release.cycleId(), box.minLon(), box.minLat(),
                        box.maxLon(), box.maxLat()).stream()
                .map(NavaidService::toDto)
                .toList();
    }

    private static NavaidDto toDto(Navaid navaid) {
        return new NavaidDto(
                navaid.ident(),
                navaid.type(),
                navaid.lat(),
                navaid.lon(),
                navaid.frequencyKhz(),
                navaid.magneticVariationDeg());
    }

    public record BoundingBox(double minLon, double minLat, double maxLon, double maxLat) {

        public static BoundingBox parse(String value) {
            if (value == null || value.isBlank()) {
                throw new InvalidQueryException("bbox is required as minLon,minLat,maxLon,maxLat");
            }
            String[] parts = value.split(",");
            if (parts.length != 4) {
                throw new InvalidQueryException(
                        "bbox must contain four comma-separated values: minLon,minLat,maxLon,maxLat");
            }
            double[] numbers = new double[4];
            for (int index = 0; index < 4; index++) {
                try {
                    numbers[index] = Double.parseDouble(parts[index].trim());
                } catch (NumberFormatException exception) {
                    throw new InvalidQueryException("bbox value is not a number: " + parts[index]);
                }
            }
            BoundingBox box = new BoundingBox(numbers[0], numbers[1], numbers[2], numbers[3]);
            box.validate();
            return box;
        }

        private void validate() {
            if (minLat < -90 || maxLat > 90 || minLat > maxLat) {
                throw new InvalidQueryException("bbox latitudes must satisfy -90 <= minLat <= maxLat <= 90");
            }
            if (minLon < -180 || maxLon > 180 || minLon > maxLon) {
                throw new InvalidQueryException(
                        "bbox longitudes must satisfy -180 <= minLon <= maxLon <= 180");
            }
        }
    }
}

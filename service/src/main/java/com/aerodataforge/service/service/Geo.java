package com.aerodataforge.service.service;

public final class Geo {

    public static final double EARTH_RADIUS_NM = 3440.065;
    private static final double DEG_TO_RAD = Math.PI / 180.0;
    private static final double RAD_TO_DEG = 180.0 / Math.PI;

    private Geo() {
    }

    public static double haversineNm(double lat1, double lon1, double lat2, double lon2) {
        double phi1 = lat1 * DEG_TO_RAD;
        double phi2 = lat2 * DEG_TO_RAD;
        double deltaPhi = (lat2 - lat1) * DEG_TO_RAD;
        double deltaLambda = (lon2 - lon1) * DEG_TO_RAD;
        double a = Math.sin(deltaPhi / 2) * Math.sin(deltaPhi / 2)
                + Math.cos(phi1) * Math.cos(phi2)
                * Math.sin(deltaLambda / 2) * Math.sin(deltaLambda / 2);
        return 2 * EARTH_RADIUS_NM * Math.asin(Math.sqrt(Math.min(1.0, Math.max(0.0, a))));
    }

    public static double initialBearingDeg(double lat1, double lon1, double lat2, double lon2) {
        double phi1 = lat1 * DEG_TO_RAD;
        double phi2 = lat2 * DEG_TO_RAD;
        double deltaLambda = (lon2 - lon1) * DEG_TO_RAD;
        double x = Math.sin(deltaLambda) * Math.cos(phi2);
        double y = Math.cos(phi1) * Math.sin(phi2)
                - Math.sin(phi1) * Math.cos(phi2) * Math.cos(deltaLambda);
        double bearing = Math.atan2(x, y) * RAD_TO_DEG;
        return (bearing + 360.0) % 360.0;
    }
}

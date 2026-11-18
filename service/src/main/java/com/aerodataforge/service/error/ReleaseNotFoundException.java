package com.aerodataforge.service.error;

public class ReleaseNotFoundException extends RuntimeException {

    public ReleaseNotFoundException(String cycleId) {
        super("Release cycle not found: " + cycleId);
    }
}

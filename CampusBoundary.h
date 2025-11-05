#ifndef CAMPUS_BOUNDARY_H
#define CAMPUS_BOUNDARY_H

class CampusBoundary {
public:
    CampusBoundary() : minLat(20.0), maxLat(20.1), minLon(85.0), maxLon(85.1) {}
    bool isWithinBounds(double lat, double lon) const {
        return lat >= minLat && lat <= maxLat && lon >= minLon && lon <= maxLon;
    }

private:
    double minLat, maxLat, minLon, maxLon;
};

#endif // CAMPUS_BOUNDARY_H
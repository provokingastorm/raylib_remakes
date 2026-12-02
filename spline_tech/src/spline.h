#ifndef SURFER_SPLINE_H
#define SURFER_SPLINE_H

/* Supply at least two strictly increasing stations and count slots in each
 * coefficient array. Values outside the profile extend the end intervals. */
typedef struct spline_s
{
    const float *stations;
    unsigned count;
    float *a, *b, *c, *d;
} spline_t;

void spline_compute(const spline_t *spline, const float *height);
unsigned spline_interval(const spline_t *spline, float station);
/* Reuse the interval when sampling height, slope and curvature together. */
float spline_height_at(const spline_t *spline, float station, unsigned interval);
float spline_slope_at(const spline_t *spline, float station, unsigned interval);
float spline_curvature_at(const spline_t *spline, float station, unsigned interval);
float spline_height(const spline_t *spline, float station);
float spline_slope(const spline_t *spline, float station);
float spline_curvature(const spline_t *spline, float station);

#endif

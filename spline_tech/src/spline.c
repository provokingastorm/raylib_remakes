#include "spline.h"

#include <assert.h>

void spline_compute(const spline_t *spline, const float *y)
{
    const float *x = spline->stations;
    float *a = spline->a, *b = spline->b, *c = spline->c, *d = spline->d;
    unsigned n = spline->count;
    assert(n >= 2);
    // Solve the tridiagonal system for half the second derivative at each
    // knot. The two endpoints have zero curvature (natural boundary).
    b[0] = 0;
    a[0] = 0;
    for (unsigned i = 0; i < n - 1; ++i)
    {
        c[i] = x[i + 1] - x[i];
        assert(c[i] > 0);
        d[i] = (y[i + 1] - y[i]) / c[i];
        if (i > 0)
        {
            const float diagonal = 2 * (c[i - 1] + c[i]) - c[i - 1] * a[i - 1];
            a[i] = c[i] / diagonal;
            b[i] = (3 * (d[i] - d[i - 1]) - c[i - 1] * b[i - 1]) / diagonal;
        }
    }
    b[n - 1] = 0;
    for (unsigned i = n - 1; i-- > 0;)
    {
        b[i] -= a[i] * b[i + 1];
        const float width = c[i];
        a[i] = (b[i + 1] - b[i]) / (3 * width);
        c[i] = d[i] - width * (2 * b[i] + b[i + 1]) / 3;
        d[i] = y[i];
    }
}

unsigned spline_interval(const spline_t *spline, float station)
{
    unsigned low = 0, high = spline->count - 1;
    while (high - low > 1)
    {
        unsigned mid = low + (high - low) / 2;
        if (spline->stations[mid] < station)
        {
            low = mid;
        }
        else
        {
            high = mid;
        }
    }
    return low;
}

float spline_height_at(const spline_t *spline, float station, unsigned i)
{
    const float t = station - spline->stations[i];
    return ((spline->a[i] * t + spline->b[i]) * t + spline->c[i]) * t + spline->d[i];
}

float spline_height(const spline_t *spline, float station)
{
    return spline_height_at(spline, station, spline_interval(spline, station));
}

float spline_slope_at(const spline_t *spline, float station, unsigned i)
{
    const float t = station - spline->stations[i];
    return (3 * spline->a[i] * t + 2 * spline->b[i]) * t + spline->c[i];
}

float spline_slope(const spline_t *spline, float station)
{
    return spline_slope_at(spline, station, spline_interval(spline, station));
}

float spline_curvature_at(const spline_t *spline, float station, unsigned i)
{
    const float t = station - spline->stations[i];
    return 6 * spline->a[i] * t + 2 * spline->b[i];
}

float spline_curvature(const spline_t *spline, float station)
{
    return spline_curvature_at(spline, station, spline_interval(spline, station));
}

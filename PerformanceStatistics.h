#pragma once


// Stores the calculated statistics of a monitoring session.
struct StatisticsInfo
{
    double minimumUsage = 0.0;
    double maximumUsage = 0.0;
    double averageUsage = 0.0;

    unsigned long long sampleCount = 0;
};


// Maintains historical utilization statistics.
class PerformanceStatistics
{
public:

    // Adds a valid utilization sample.
    void AddSample(double usage);
    void Reset();

    // Returns the current calculated statistics.
    StatisticsInfo GetStatistics() const;

private:

    // Stores the lowest and highest recorded utilization.
    double m_minimumUsage = 0.0;
    double m_maximumUsage = 0.0;

    // Stores the accumulated utilization values.
    double m_totalUsage = 0.0;

    // Stores the number of valid samples collected.
    unsigned long long m_sampleCount = 0;
};
#include "PerformanceStatistics.h"


// Adds a valid utilization sample to the session.
void PerformanceStatistics::AddSample(double usage)
{
    // Reject invalid utilization values.
    // This condition also rejects NaN values.
    if (!(usage >= 0.0 && usage <= 100.0))
    {
        return;
    }

    // Initialize minimum and maximum using the first sample.
    if (m_sampleCount == 0)
    {
        m_minimumUsage = usage;
        m_maximumUsage = usage;
    }
    else
    {
        // Update minimum utilization.
        if (usage < m_minimumUsage)
        {
            m_minimumUsage = usage;
        }

        // Update maximum utilization.
        if (usage > m_maximumUsage)
        {
            m_maximumUsage = usage;
        }
    }

    // Add the current utilization to the accumulated total.
    m_totalUsage += usage;

    // Increment the valid sample count.
    m_sampleCount++;
}


// Returns the current historical statistics.
StatisticsInfo PerformanceStatistics::GetStatistics() const
{
    StatisticsInfo statistics;

    // Return initialized values if no samples are available.
    if (m_sampleCount == 0)
    {
        return statistics;
    }

    // Copy the recorded minimum and maximum values.
    statistics.minimumUsage = m_minimumUsage;
    statistics.maximumUsage = m_maximumUsage;

    // Calculate the arithmetic mean.
    statistics.averageUsage =
        m_totalUsage / static_cast<double>(m_sampleCount);

    // Copy the total number of valid samples.
    statistics.sampleCount = m_sampleCount;

    return statistics;
}
void PerformanceStatistics::Reset()
{
    *this = PerformanceStatistics{};
}

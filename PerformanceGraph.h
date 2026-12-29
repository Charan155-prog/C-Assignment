#pragma once

#include <afxwin.h>
#include <deque>

// Stores a performance value and its recording time.
struct PerformanceSample
{
    double value;
    ULONGLONG timestamp;
};


// Reusable custom control for displaying performance history.
class PerformanceGraph : public CStatic
{
public:

    // Constructor.
    PerformanceGraph();

    // Adds a new performance sample.
    void AddSample(double value);

    // Configures the graph title and line colour.
    void SetGraphAppearance(const CString& title, COLORREF lineColor);

    // Clears all historical samples.
    void Clear();

protected:

    // Handles graph painting.
    afx_msg void OnPaint();

    // Prevents unnecessary background erasing.
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);

    DECLARE_MESSAGE_MAP()

private:

    // Draws the complete graph.
    void DrawGraph(CDC& dc);

    // Removes samples older than the history duration.
    void RemoveExpiredSamples(ULONGLONG currentTime);

    CString m_graphTitle;
    COLORREF m_lineColor;

    // Stores performance values with their timestamps.
    std::deque<PerformanceSample> m_samples;

    // Maximum history duration in milliseconds.
    const ULONGLONG m_historyDurationMs = 60000;
};

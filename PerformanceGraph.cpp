#include "pch.h"
#include "PerformanceGraph.h"

namespace
{
class ScopedGdiSelection
{
public:
    ScopedGdiSelection(HDC dc, HGDIOBJ object) : m_dc(dc), m_old(::SelectObject(dc, object)) {}
    ~ScopedGdiSelection() { Restore(); }
    bool IsValid() const { return m_old != nullptr && m_old != HGDI_ERROR; }
    void Restore() { if (IsValid()) ::SelectObject(m_dc, m_old); m_old = nullptr; }
    ScopedGdiSelection(const ScopedGdiSelection&) = delete;
    ScopedGdiSelection& operator=(const ScopedGdiSelection&) = delete;
private:
    HDC m_dc;
    HGDIOBJ m_old;
};
}


BEGIN_MESSAGE_MAP(PerformanceGraph, CStatic)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()


PerformanceGraph::PerformanceGraph()
    : m_graphTitle(_T("CPU Utilization History")),
      m_lineColor(RGB(255, 0, 0))
{
}


// Updates the graph appearance without changing history.
void PerformanceGraph::SetGraphAppearance(const CString& title, COLORREF lineColor)
{
    m_graphTitle = title;
    m_lineColor = lineColor;

    if (GetSafeHwnd() != nullptr)
    {
        Invalidate(FALSE);
    }
}


// Adds a new performance sample.
void PerformanceGraph::AddSample(double value)
{
    // Keep the value within the valid percentage range.
    if (value < 0.0)
    {
        value = 0.0;
    }
    else if (value > 100.0)
    {
        value = 100.0;
    }

    // Get the current elapsed system time in milliseconds.
    ULONGLONG currentTime = GetTickCount64();

    // Create a new sample containing the value and timestamp.
    PerformanceSample sample;

    sample.value = value;
    sample.timestamp = currentTime;

    // Add the latest sample to the end of the queue.
    m_samples.push_back(sample);

    // Remove samples older than 60 seconds.
    RemoveExpiredSamples(currentTime);

    // Request graph repainting.
    if (GetSafeHwnd() != nullptr)
    {
        Invalidate(FALSE);
    }
}


// Removes samples outside the history duration.
void PerformanceGraph::RemoveExpiredSamples(
    ULONGLONG currentTime)
{
    while (!m_samples.empty())
    {
        // Calculate the age of the oldest sample.
        ULONGLONG sampleAge =
            currentTime - m_samples.front().timestamp;

        // Remove the sample if it is older than 60 seconds.
        if (sampleAge > m_historyDurationMs)
        {
            m_samples.pop_front();
        }
        else
        {
            // Remaining samples are newer.
            break;
        }
    }
}


// Clears all historical samples.
void PerformanceGraph::Clear()
{
    m_samples.clear();

    if (GetSafeHwnd() != nullptr)
    {
        Invalidate(FALSE);
    }
}


// Handles painting of the graph control.
void PerformanceGraph::OnPaint()
{
    CPaintDC dc(this);
    try
    {

        CRect clientRect;
        GetClientRect(&clientRect);

        // Avoid drawing into an invalid control area.
        if (clientRect.Width() <= 0 ||
            clientRect.Height() <= 0)
        {
            return;
        }

        // Create an off-screen device context.
        CDC memoryDC;

        if (!memoryDC.CreateCompatibleDC(&dc))
        {
            DrawGraph(dc);
            return;
        }

        // Create an off-screen bitmap.
        CBitmap bitmap;

        if (!bitmap.CreateCompatibleBitmap(
            &dc,
            clientRect.Width(),
            clientRect.Height()))
        {
            DrawGraph(dc);
            return;
        }

        // Select the bitmap into the memory device context.
        ScopedGdiSelection bitmapSelection(memoryDC.GetSafeHdc(), bitmap.GetSafeHandle());

        // Fall back to direct painting if selection fails.
        if (!bitmapSelection.IsValid())
        {
            DrawGraph(dc);
            return;
        }

        // Draw the graph into the off-screen buffer.
        DrawGraph(memoryDC);

        // Copy the completed graph to the screen.
        if (!dc.BitBlt(
            0,
            0,
            clientRect.Width(),
            clientRect.Height(),
            &memoryDC,
            0,
            0,
            SRCCOPY
        ))
        {
            DrawGraph(dc);
        }

        // Restore the original bitmap.
        bitmapSelection.Restore();
    }
    catch (CException* e) { e->Delete(); ::OutputDebugString(_T("Graph paint failed.\n")); }
    catch (...) { ::OutputDebugString(_T("Graph paint failed.\n")); }
}


// Prevent unnecessary background erasing.
BOOL PerformanceGraph::OnEraseBkgnd(CDC* pDC)
{
    UNREFERENCED_PARAMETER(pDC);

    return TRUE;
}


// Draws the complete performance graph.
void PerformanceGraph::DrawGraph(CDC& dc)
{
    CRect clientRect;
    GetClientRect(&clientRect);

    // Fill the complete graph background.
    dc.FillSolidRect(
        clientRect,
        RGB(255, 255, 255)
    );

    // Prevent text from covering graph lines.
    dc.SetBkMode(TRANSPARENT);

    // Set the text color.
    dc.SetTextColor(RGB(0, 0, 0));

    // Display the graph title.
    dc.TextOut(
        10,
        10,
        m_graphTitle
    );

    // Define the available plotting area.
    CRect plotRect = clientRect;

    plotRect.left += 55;
    plotRect.top += 40;
    plotRect.right -= 40;
    plotRect.bottom -= 50;

    // Ensure that sufficient drawing space is available.
    if (plotRect.Width() <= 0 ||
        plotRect.Height() <= 0)
    {
        return;
    }

    // Create a light gray pen for the grid lines.
    CPen gridPen;
    if (!gridPen.CreatePen(PS_SOLID, 1, RGB(220, 220, 220))) return;
    ScopedGdiSelection gridSelection(dc.GetSafeHdc(), gridPen.GetSafeHandle());
    if (!gridSelection.IsValid()) return;


    // Draw horizontal percentage grid lines.
    for (int percent = 0;
        percent <= 100;
        percent += 25)
    {
        int y =
            plotRect.bottom -
            (percent * plotRect.Height() / 100);

        dc.MoveTo(plotRect.left, y);
        dc.LineTo(plotRect.right, y);

        // Display the corresponding percentage.
        CString label;

        label.Format(_T("%d%%"), percent);

        dc.TextOut(5, y - 8, label);
    }


    // Draw vertical time grid lines.
    for (int secondsAgo = 0;
        secondsAgo <= 60;
        secondsAgo += 10)
    {
        int x =
            plotRect.right -
            (secondsAgo * plotRect.Width() / 60);

        dc.MoveTo(x, plotRect.top);
        dc.LineTo(x, plotRect.bottom);

        // Prepare the time-axis label.
        CString timeLabel;

        if (secondsAgo == 0)
        {
            timeLabel = _T("Now");
        }
        else
        {
            timeLabel.Format(
                _T("%ds ago"),
                secondsAgo
            );
        }

        // Center the label below its grid line.
        CSize textSize =
            dc.GetTextExtent(timeLabel);

        dc.TextOut(
            x - textSize.cx / 2,
            plotRect.bottom + 8,
            timeLabel
        );
    }

    // Restore the original pen.
    gridSelection.Restore();


    // Draw a border without filling the plot area.
    dc.MoveTo(plotRect.left, plotRect.top);
    dc.LineTo(plotRect.right, plotRect.top);
    dc.LineTo(plotRect.right, plotRect.bottom);
    dc.LineTo(plotRect.left, plotRect.bottom);
    dc.LineTo(plotRect.left, plotRect.top);


    // Display the graph history information.
    dc.TextOut(
        plotRect.left,
        plotRect.bottom + 28,
        _T("Utilization History - Last 60 Seconds")
    );


    // Wait until at least two readings are available.
    if (m_samples.size() < 2)
    {
        dc.TextOut(
            plotRect.left + 20,
            plotRect.top + 20,
            _T("Waiting for performance samples...")
        );

        return;
    }


    // Use the latest sample time as the graph's
    // current time reference.
    ULONGLONG currentTime =
        m_samples.back().timestamp;


    // Create the pen for the history line.
    CPen graphPen;
    if (!graphPen.CreatePen(PS_SOLID, 2, m_lineColor)) return;
    ScopedGdiSelection graphSelection(dc.GetSafeHdc(), graphPen.GetSafeHandle());
    if (!graphSelection.IsValid()) return;


    // Plot every stored performance sample.
    for (size_t i = 0;
        i < m_samples.size();
        ++i)
    {
        const PerformanceSample& sample =
            m_samples[i];

        // Calculate how old this sample is.
        ULONGLONG sampleAge =
            currentTime - sample.timestamp;

        // Convert sample age into an X coordinate.
        int x =
            plotRect.right -
            static_cast<int>(
                (static_cast<double>(sampleAge) /
                    m_historyDurationMs) *
                plotRect.Width()
                );

        // Convert utilization into a Y coordinate.
        int y =
            plotRect.bottom -
            static_cast<int>(
                (sample.value / 100.0) *
                plotRect.Height()
                );

        // Set the first drawing position.
        if (i == 0)
        {
            dc.MoveTo(x, y);
        }
        else
        {
            // Connect to the previous sample.
            dc.LineTo(x, y);
        }
    }

    // Restore the original drawing pen.
    graphSelection.Restore();
}

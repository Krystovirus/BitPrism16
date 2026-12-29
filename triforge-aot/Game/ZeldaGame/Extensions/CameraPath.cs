using System;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding, Game.Camera.Play): the way a mod's camera goes through its points, each reached so many frames after the one before.
/// One curve through all of them: it starts and stops gently, does not stop at a point on the way, never goes past the points on
/// either side of it, and stands still between two that are the same. The zoom goes along, by the same part each frame to the eye.
/// </summary>
public sealed class CameraPath
{
    /// <summary>A point: the place to look at (as Link's top left would be), or Link himself; its zoom (null: as it is).</summary>
    public readonly record struct Point(double X, double Y, bool OnLink, int Frames, double? Zoom);

    private readonly Point[] _points;   // the first: where the camera was
    private readonly double[] _times;
    private int _frame;

    public CameraPath(double x, double y, double zoom, ReadOnlySpan<Point> points)
    {
        _points = new Point[points.Length + 1];
        _times = new double[points.Length + 1];
        _points[0] = new Point(x, y, false, 0, zoom);
        for (int i = 0; i < points.Length; i++)
        {
            _points[i + 1] = points[i] with { Frames = Math.Max(1, points[i].Frames), Zoom = points[i].Zoom ?? _points[i].Zoom };
            _times[i + 1] = _times[i] + _points[i + 1].Frames;
            HasZoom |= points[i].Zoom != null;
        }
    }

    /// <summary>One of the points has a zoom of its own.</summary>
    public bool HasZoom { get; }
    /// <summary>It ends on Link: the camera follows him again then.</summary>
    public bool EndsOnLink => _points[^1].OnLink;
    public bool Ended => _frame >= _times[^1];

    /// <summary>The next frame's place and zoom.</summary>
    public (double X, double Y, double Zoom) Next(double linkX, double linkY)
    {
        double t = Math.Min(++_frame, _times[^1]);
        int i = 1;
        while (i < _points.Length - 1 && _times[i] < t)
            i++;
        return (At(i, t, p => p.OnLink ? linkX : p.X), At(i, t, p => p.OnLink ? linkY : p.Y), Math.Exp(At(i, t, p => Math.Log(p.Zoom.Value))));
    }

    // One of the values between points i - 1 and i (a cubic with these slopes at its ends).
    private double At(int i, double t, Func<Point, double> of)
    {
        double span = _times[i] - _times[i - 1], u = (t - _times[i - 1]) / span, a = of(_points[i - 1]), b = of(_points[i]);
        double from = Slope(i - 1, of) * span, to = Slope(i, of) * span;
        double u2 = u * u, u3 = u2 * u;
        return a * (2 * u3 - 3 * u2 + 1) + from * (u3 - 2 * u2 + u) + b * (3 * u2 - 2 * u3) + to * (u3 - u2);
    }

    // How fast it goes at a point, a frame: none at the ends and where it turns back, else no more than keeps it between its neighbours.
    private double Slope(int i, Func<Point, double> of)
    {
        if (i == 0 || i == _points.Length - 1)
            return 0;
        double before = (of(_points[i]) - of(_points[i - 1])) / (_times[i] - _times[i - 1]), after = (of(_points[i + 1]) - of(_points[i])) / (_times[i + 1] - _times[i]);
        if (before * after <= 0)
            return 0;
        return Math.Sign(after) * Math.Min(Math.Abs(before + after) / 2, 3 * Math.Min(Math.Abs(before), Math.Abs(after)));
    }
}

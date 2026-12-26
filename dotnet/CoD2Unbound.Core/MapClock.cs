namespace CoD2Unbound.Core;

/// <summary>The time of the match seen from above. While it plays, the map asks for a step with every picture of the screen, and
/// the lists beside it follow a few times a second. While it stands still, nothing runs.</summary>
public sealed class MapClock
{
    public static readonly (double Value, string Title)[] Speeds = [(0.5, "½×"), (1, "1×"), (2, "2×"), (4, "4×"), (8, "8×")];

    private double? last;
    private double told;

    public MapClock(long start, long end, long? time = null)
    {
        (Start, End) = (start, Math.Max(start, end));
        Exact = Time = Math.Clamp(time ?? start, Start, End);
    }

    public long Start { get; }
    public long End { get; }
    /// <summary>For the lists and the time line.</summary>
    public long Time { get; private set; }
    /// <summary>To the millisecond and less, for the map.</summary>
    public double Exact { get; private set; }
    public bool Playing { get; private set; }
    public double Speed { get; private set; } = 1;

    /// <summary>With every step: the map draws itself again.</summary>
    public event Action? Moved;
    /// <summary>A few times a second, and at once when it is started, stopped or moved.</summary>
    public event Action? Told;

    public void Play()
    {
        if (Playing)
            return;
        if (Exact >= End)
            Exact = Start;
        last = null;
        Playing = true;
        Tell();
    }

    public void Pause()
    {
        if (!Playing)
            return;
        Playing = false;
        Tell();
    }

    public void Toggle()
    {
        if (Playing)
            Pause();
        else
            Play();
    }

    public void Seek(long time)
    {
        Exact = Math.Clamp(time, Start, End);
        Tell();
    }

    public void SetSpeed(double speed)
    {
        Speed = speed;
        Told?.Invoke();
    }

    /// <summary>One slower or faster.</summary>
    public void ChangeSpeed(int step)
    {
        int index = Array.FindIndex(Speeds, speed => speed.Value == Speed) + step;
        if (index >= 0 && index < Speeds.Length)
            SetSpeed(Speeds[index].Value);
    }

    /// <summary>One picture of the screen, <paramref name="now"/> in seconds. After a pause of the system's own, as behind another
    /// window, the match goes on where it was.</summary>
    public void Step(double now)
    {
        if (!Playing)
            return;
        double passed = Math.Min(250, (now - (last ?? now)) * 1000);
        last = now;
        Exact = Math.Min(End, Exact + (passed * Speed));
        if (Exact >= End)
        {
            Playing = false;
            Tell();
        }
        else if (now - told >= 0.25)
        {
            told = now;
            Tell();
        }
        else
            Moved?.Invoke();
    }

    private void Tell()
    {
        Time = (long)Exact;
        Moved?.Invoke();
        Told?.Invoke();
    }
}

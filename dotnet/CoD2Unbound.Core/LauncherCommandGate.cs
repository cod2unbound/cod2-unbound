namespace CoD2Unbound.Core;

/// <summary>Serializes commands issued by one launcher dispatcher.</summary>
public sealed class LauncherCommandGate
{
    private readonly SemaphoreSlim available = new(1);
    public bool IsBusy { get; private set; }

    public async Task<bool> EnterAsync(Func<bool> isClosing, bool waitForBusyCommand = true)
    {
        if (isClosing())
            return false;
        if (waitForBusyCommand)
            await available.WaitAsync();
        else if (!available.Wait(0))
            return false;
        if (isClosing())
        {
            available.Release();
            return false;
        }
        IsBusy = true;
        return true;
    }

    public void Leave()
    {
        IsBusy = false;
        available.Release();
    }
}

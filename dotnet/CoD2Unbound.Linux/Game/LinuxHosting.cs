using CoD2Unbound.Core;
using System.Net;
using System.Net.Sockets;
using DesktopUdpTransport = CoD2Unbound.Windows.Platform.WindowsUdpTransport;

namespace CoD2Unbound.Linux;

internal sealed class LinuxHosting
{
    internal bool LoopbackOnly { get; }
    internal string Root { get; }
    internal LinuxHostingFiles Files { get; }
    internal LinuxHostedDashboard Dashboard { get; } = new();
    internal HostingSession Session { get; }
    internal IUdpTransport Transport { get; }

    internal LinuxHosting(string home, LinuxProcessSupervisor supervisor, bool loopbackOnly)
    {
        LoopbackOnly = loopbackOnly;
        Root = Path.Join(home, "hosting");
        Files = new(Root);
        var address = loopbackOnly ? IPAddress.Loopback : IPAddress.Any;
        Transport = new DesktopUdpTransport(loopbackOnly);
        Session = new(supervisor, Files, new LinuxGameFiles(), Transport, TimeProvider.System,
            port => Available(address, port), address.ToString(), LinuxProcessSupervisor.Dedicated);
    }

    private static bool Available(IPAddress address, int port)
    {
        try
        {
            using var socket = new UdpClient(new IPEndPoint(address, port));
            return true;
        }
        catch (SocketException) { return false; }
    }
}

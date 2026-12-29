// servidor sem janela, só em 127.0.0.1, para os testes
using System; using System.Net; using System.Threading;
namespace Ponte { static class T { static void Main(string[] a) {
  Log.Line += (l, s) => { Console.WriteLine(s); Console.Out.Flush(); };
  var f = new FtpServer { Root = a[0], Port = int.Parse(a[1]), Bind = IPAddress.Loopback }; f.Start();
  Console.WriteLine("PRONTO"); Console.Out.Flush(); Thread.Sleep(Timeout.Infinite); } } }

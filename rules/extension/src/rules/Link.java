package rules;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.LinkedBlockingQueue;

/**
 * Die Leitung zu den Plugins: Textzeilen ueber einen Anschluss, der nur auf
 * diesem Rechner erreichbar ist. Netz-Threads fassen Bitwig nie an, sie fuellen
 * nur Warteschlangen; gelesen wird im Takt der Extension.
 */
final class Link {
  static final int FIRST_PORT = 48753, PORTS = 5;

  static final class Client {
    final Socket socket;
    final LinkedBlockingQueue<String> out = new LinkedBlockingQueue<>(20000);
    boolean fresh = true;                       // braucht noch das volle Bild (nur Extension-Thread)

    Client(Socket s) { socket = s; }
    void send(String line) { if (!out.offer(line)) close(); }   // wer nicht mehr liest, fliegt raus
    void close() { try { socket.close(); } catch (IOException e) { /* war schon zu */ } }
  }

  final List<Client> clients = new CopyOnWriteArrayList<>();
  final ConcurrentLinkedQueue<String> in = new ConcurrentLinkedQueue<>();
  private ServerSocket server;

  /** @return der Port oder -1 */
  int open() {
    for (int i = 0; i < PORTS; ++i) {
      try {
        ServerSocket s = new ServerSocket();
        s.setReuseAddress(true);
        s.bind(new InetSocketAddress(InetAddress.getByAddress(new byte[] {127, 0, 0, 1}), FIRST_PORT + i), 8);
        server = s;
        start("rules-accept", this::accept);
        return s.getLocalPort();
      } catch (IOException e) { /* belegt, naechster */ }
    }
    return -1;
  }

  void close() {
    try { if (server != null) server.close(); } catch (IOException e) { /* egal */ }
    for (Client c : clients) c.close();
  }

  void send(String line) { for (Client c : clients) if (!c.fresh) c.send(line); }

  private static void start(String name, Runnable r) {
    Thread t = new Thread(r, name);
    t.setDaemon(true);
    t.start();
  }

  private void accept() {
    while (!server.isClosed()) {
      try {
        Socket s = server.accept();
        s.setTcpNoDelay(true);
        Client c = new Client(s);
        start("rules-write", () -> write(c));
        start("rules-read", () -> read(c));
        clients.add(c);
      } catch (IOException e) { /* geschlossen, die Schleife endet */ }
    }
  }

  private void read(Client c) {
    try (BufferedReader r = new BufferedReader(new InputStreamReader(c.socket.getInputStream(), StandardCharsets.UTF_8))) {
      for (String line; (line = r.readLine()) != null; ) in.add(line);
    } catch (IOException e) { /* Plugin weg */ }
    clients.remove(c);
    c.close();
    c.out.offer("");
  }

  private void write(Client c) {
    try {
      java.io.OutputStream o = new java.io.BufferedOutputStream(c.socket.getOutputStream(), 1 << 16);
      while (!c.socket.isClosed()) {
        o.write((c.out.take() + "\n").getBytes(StandardCharsets.UTF_8));
        if (c.out.isEmpty()) o.flush();
      }
    } catch (IOException | InterruptedException e) { c.close(); }
  }
}

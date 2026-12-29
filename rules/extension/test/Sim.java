import com.bitwig.extension.controller.ControllerExtension;
import com.bitwig.extension.controller.ControllerExtensionDefinition;
import com.bitwig.extension.controller.api.*;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.lang.reflect.*;
import java.util.*;
import java.util.concurrent.*;

/** Ein nachgespieltes Bitwig fuer den Test: eine Spur, Launcher-Clips, eine Drum Machine. Steuerung ueber Textzeilen. */
public class Sim {
  static final ScheduledExecutorService MAIN = Executors.newSingleThreadScheduledExecutor();
  static final Random RND = new Random(7);
  static final int W = 192, H = 16;

  static class ClipData { double beats = 4; final Map<Integer, double[]> notes = new TreeMap<>(); }   // Taste*1000+Schritt -> Velocity 0..1, Dauer
  static final Map<Integer, ClipData> clips = new TreeMap<>();
  static int selected = 0, baseKey = 0, writes = 0;
  static boolean started = false;
  static int lateLength = 10;

  /** Jedes Bitwig-Objekt ist ein Knoten; Werte merken sich ihren Inhalt und ihre Beobachter. */
  static class Node implements InvocationHandler {
    final String path; final Class<?> type; Object value; final List<Object> observers = new ArrayList<>(); final List<Object> raw = new ArrayList<>();
    final Object proxy;
    Node(String p, Class<?> t) { path = p; type = t; proxy = Proxy.newProxyInstance(Sim.class.getClassLoader(), new Class<?>[] {t}, this); }

    @Override public Object invoke(Object self, Method m, Object[] a) throws Throwable {
      final String n = m.getName();
      Class<?> r = m.getReturnType();
      if (n.equals("getItemAt")) r = type == DrumPadBank.class ? DrumPad.class : type == DeviceBank.class ? Device.class : ClipLauncherSlot.class;
      if (n.equals("hashCode") && a == null) return System.identityHashCode(this);
      if (n.equals("equals")) return self == a[0];
      if (n.equals("toString")) return path;
      final Object special = Sim.special(this, n, a);
      if (special != NONE) return special;
      if (n.equals("markInterested") || n.equals("subscribe")) { if (started) throw new IllegalStateException("markInterested nach init"); marked.add(path); return null; }
      if (n.equals("addValueObserver")) { observers.add(a[a.length - 1]); marked.add(path); return null; }
      if (n.equals("addRawValueObserver")) { raw.add(a[0]); marked.add(path); return null; }
      if (n.equals("get") || n.equals("getAsBoolean") || n.equals("getAsInt") || n.equals("getRaw") || n.equals("getAsDouble")) {
        if (!marked.contains(path)) throw new IllegalStateException(path + " ohne markInterested gelesen");
        return as(value, r);
      }
      if (n.equals("set") || n.equals("setRaw") || n.equals("setImmediately")) {
        if (!started) throw new IllegalStateException(path + ".set() waehrend init");
        change(a[0]); return null;
      }
      if (r == void.class) return null;
      if (r.isPrimitive() || r == String.class) return as(null, r);
      if (!r.isInterface()) return null;
      return node(path + "." + n + (a == null ? "" : Arrays.toString(a).replaceAll("Lambda[^,\\]]*", "")), r).proxy;
    }
    void change(Object v) {
      if (Objects.equals(v, value)) return;
      value = v;
      tell();
    }
    void tell() { for (Object o : observers) call(o, value); for (Object o : raw) call(o, value); }
  }
  static final Object NONE = new Object();
  static final Set<String> marked = new HashSet<>();
  static final Map<String, Node> nodes = new HashMap<>();
  static Node node(String path, Class<?> t) { return nodes.computeIfAbsent(path, p -> new Node(p, t)); }
  static void put(String path, Object v) { Node n = nodes.get(path); if (n == null) { System.out.println("FEHLT " + path); return; } n.change(v); }

  static Object as(Object v, Class<?> t) {
    if (t == boolean.class) return v instanceof Boolean ? v : Boolean.FALSE;
    if (t == int.class) return v instanceof Number ? ((Number) v).intValue() : 0;
    if (t == double.class) return v instanceof Number ? ((Number) v).doubleValue() : 0.0;
    if (t == long.class) return 0L;
    if (t == float.class) return 0f;
    if (t == String.class) return v == null ? "" : v.toString();
    return v;
  }
  static void call(Object callback, Object v) {
    for (Method m : callback.getClass().getMethods()) {
      if (m.getDeclaringClass() == Object.class || m.getParameterCount() != 1 || Modifier.isStatic(m.getModifiers())) continue;
      final Class<?> t = m.getParameterTypes()[0];
      if (t == Object.class && callback.getClass().getMethods().length > 10 && !m.getName().equals("valueChanged")) continue;
      try { m.setAccessible(true); m.invoke(callback, t.isPrimitive() || t == String.class ? as(v, t) : v); return; } catch (ReflectiveOperationException e) { throw new RuntimeException(e.getCause() != null ? e.getCause() : e); }
    }
  }

  static final String TRACK = "host.createCursorTrack[rules, Rules, 0, 64, true]", CLIP = TRACK + ".createLauncherCursorClip[rules, Rules, 192, 16]";
  static final String SLOTS = TRACK + ".clipLauncherSlotBank", DEV = TRACK + ".createDeviceBank[8].getItemAt[1]", PADS = DEV + ".createDrumPadBank[16]";
  static final List<Object> stepObservers = new ArrayList<>();

  static Object special(Node o, String n, Object[] a) {
    if (o.path.equals("host")) {
      if (n.equals("scheduleTask")) { MAIN.schedule(() -> { try { ((Runnable) a[0]).run(); } catch (Throwable t) { t.printStackTrace(); } }, ((Number) a[1]).longValue(), TimeUnit.MILLISECONDS); return null; }
      if (n.equals("println") || n.equals("errorln")) { System.out.println("LOG " + (n.equals("errorln") ? "ERROR " : "") + a[0]); return null; }
    }
    if ((n.equals("getEnumSetting") || n.equals("getNumberSetting"))) {
      final Node s = node("set:" + a[0], n.startsWith("getE") ? SettableEnumValue.class : SettableRangedValue.class);
      s.value = a[a.length - 1];
      return s.proxy;
    }
    if (o.path.equals(CLIP)) {
      if (n.equals("addNoteStepObserver")) { stepObservers.add(a[0]); return null; }
      if (n.equals("scrollToKey")) { final Map<Integer, double[]> old = view(); baseKey = (Integer) a[0]; diff(old); return null; }
      if (n.equals("getStep")) return step((Integer) a[1], (Integer) a[2], null);
      if (n.equals("setStep")) { final int k = a.length - 4; write((Integer) a[k], (Integer) a[k + 1], new double[] {(Integer) a[k + 2] / 127.0, (Double) a[k + 3]}); return null; }
      if (n.equals("clearStep")) { final int k = a.length - 2; write((Integer) a[k], (Integer) a[k + 1], null); return null; }
    }
    if (o.path.equals(CLIP + ".getLoopLength") && n.equals("set")) {
      final ClipData c = clips.get(selected);
      final double v = (Double) a[0];
      ++writes;
      later(() -> { if (c != null) { c.beats = v; if (clips.get(selected) == c) o.change(v); } });
      return null;
    }
    if (o.path.equals(SLOTS)) {
      if (n.equals("createEmptyClip")) { final int s = (Integer) a[0]; final ClipData c = new ClipData(); c.beats = (Integer) a[1]; clips.put(s, c); put(SLOTS + ".getItemAt[" + s + "].hasContent", true); return null; }
      if (n.equals("select")) { select((Integer) a[0]); return null; }
    }
    return NONE;
  }

  static long lastEcho = 0;
  static final Queue<Runnable> ECHOES = new ArrayDeque<>();
  /** Meldungen kommen verspaetet, aber in der Reihenfolge der Ereignisse. */
  static void later(Runnable r) {
    final long now = System.nanoTime();
    lastEcho = Math.max(lastEcho + 1000, now + RND.nextInt(35) * 1000000L);
    ECHOES.add(r);
    MAIN.schedule(() -> ECHOES.poll().run(), lastEcho - now, TimeUnit.NANOSECONDS);
  }
  static Object step(int x, int y, double[] v) {
    final double[] now = v != null ? v : view().get(y * 1000 + x);
    return Proxy.newProxyInstance(Sim.class.getClassLoader(), new Class<?>[] {NoteStep.class}, (p, m, a) -> {
      switch (m.getName()) {
        case "x": return x; case "y": return y; case "channel": return 0;
        case "state": return now == null || now[0] < 0 ? NoteStep.State.Empty : NoteStep.State.NoteOn;
        case "velocity": return now == null ? 0.0 : now[0];
        case "duration": return now == null ? 0.0 : now[1];
        case "setVelocity": write(x, y, new double[] {(Double) a[0], now[1]}); return null;
        default: return null;
      }
    });
  }
  static Map<Integer, double[]> view() {
    final Map<Integer, double[]> m = new TreeMap<>();
    final ClipData c = clips.get(selected);
    if (c != null) for (Map.Entry<Integer, double[]> e : c.notes.entrySet()) { final int y = e.getKey() / 1000 - baseKey; if (y >= 0 && y < H) m.put(y * 1000 + e.getKey() % 1000, e.getValue()); }
    return m;
  }
  static void write(int x, int y, double[] v) {           // wie Bitwig: wirkt sofort, wird spaeter gemeldet, erst leer, dann neu
    ++writes;
    final ClipData c = clips.get(selected);
    if (c == null) return;
    final int key = (baseKey + y) * 1000 + x;
    final boolean had = c.notes.containsKey(key);
    if (v == null) c.notes.remove(key); else c.notes.put(key, v);
    later(() -> { if (clips.get(selected) != c) return; if (had) fire(x, y, new double[] {-1, 0}); if (v != null) fire(x, y, v); });
  }
  static void fire(int x, int y, double[] v) { for (Object o : stepObservers) call(o, step(x, y, v)); }
  static void diff(Map<Integer, double[]> old) {
    final Map<Integer, double[]> now = view();
    for (Integer k : old.keySet()) if (!now.containsKey(k)) fire(k % 1000, k / 1000, new double[] {-1, 0});
    for (Map.Entry<Integer, double[]> e : now.entrySet()) if (!Arrays.equals(old.get(e.getKey()), e.getValue())) fire(e.getKey() % 1000, e.getKey() / 1000, e.getValue());
  }
  static void select(int s) {
    final Map<Integer, double[]> old = view();
    for (int i = 0; i < 64; ++i) put(SLOTS + ".getItemAt[" + i + "].isSelected", i == s);
    selected = s;
    diff(old);                                              // die Noten kommen vor der neuen Szene an, der boese Fall
    final ClipData c = clips.get(s);
    MAIN.schedule(() -> {
      put(CLIP + ".exists", c != null);
      put(CLIP + ".clipLauncherSlot.sceneIndex", s);
    }, 10, TimeUnit.MILLISECONDS);
    MAIN.schedule(() -> { if (c != null && clips.get(selected) == c) put(CLIP + ".getLoopLength", c.beats); }, lateLength, TimeUnit.MILLISECONDS);
  }

  static void command(String line) {
    final String[] a = line.split(" ");
    switch (a[0]) {
      case "clip": { final ClipData c = new ClipData(); c.beats = Double.parseDouble(a[2]); clips.put(Integer.parseInt(a[1]), c); put(SLOTS + ".getItemAt[" + a[1] + "].hasContent", true); break; }
      case "select": select(Integer.parseInt(a[1])); break;
      case "note": { final int p = Integer.parseInt(a[1]), x = Integer.parseInt(a[2]); write(x, p, a[3].equals("0") ? null : new double[] {Integer.parseInt(a[3]) / 127.0, Double.parseDouble(a[4])}); --writes; break; }
      case "len": { clips.get(selected).beats = Double.parseDouble(a[1]); put(CLIP + ".getLoopLength", clips.get(selected).beats); break; }
      case "pad": { final boolean there = a.length > 2; put(PADS + ".getItemAt[" + a[1] + "].exists", there); put(PADS + ".getItemAt[" + a[1] + "].name", there ? line.split(" ", 3)[2] : ""); break; }
      case "track": put(TRACK + ".name", line.substring(6)); break;
      case "move": { clips.put(Integer.parseInt(a[2]), clips.remove(Integer.parseInt(a[1]))); break; }
      case "late": lateLength = Integer.parseInt(a[1]); break;
      case "meter": put("host.createTransport.timeSignature.numerator", Integer.parseInt(a[1])); put("host.createTransport.timeSignature.denominator", Integer.parseInt(a[2])); break;
      case "tempo": put("host.createTransport.tempo.value", Double.parseDouble(a[1])); break;
      case "play": put("host.createTransport.isPlaying", !a[1].equals("-1")); put(CLIP + ".playingStep", Integer.parseInt(a[1])); break;
      case "opt": put("set:" + line.substring(4, line.lastIndexOf('=')), value(line.substring(line.lastIndexOf('=') + 1))); break;
      case "dump": {
        final StringBuilder b = new StringBuilder("DUMP ");
        final ClipData c = clips.get(Integer.parseInt(a[1]));
        if (c != null) { b.append(c.beats); for (Map.Entry<Integer, double[]> e : c.notes.entrySet()) b.append(' ').append(e.getKey() / 1000 - 36).append(':').append(e.getKey() % 1000).append(':').append(Math.round(e.getValue()[0] * 127)); }
        System.out.println(b);
        break;
      }
      case "writes": System.out.println("WRITES " + writes); writes = 0; break;
      case "quit": System.exit(0);
      default: System.out.println("? " + line);
    }
  }
  static Object value(String s) { try { return Double.parseDouble(s); } catch (NumberFormatException e) { return s; } }

  public static void main(String[] args) throws Exception {
    final String service = new String(Sim.class.getResourceAsStream("/META-INF/services/com.bitwig.extension.ExtensionDefinition").readAllBytes()).trim();
    final ControllerExtensionDefinition d = (ControllerExtensionDefinition) Class.forName(service).getDeclaredConstructor().newInstance();
    System.out.println("DEF " + d.getName() + " " + d.getVersion() + " " + d.getId() + " API " + d.getRequiredAPIVersion());
    final ControllerExtension e = d.createInstance((ControllerHost) node("host", ControllerHost.class).proxy);
    MAIN.submit(() -> {
      try {
        e.init();
        started = true;
        put(TRACK + ".name", "Drums"); put(TRACK + ".exists", true); put(TRACK + ".position", 2);
        put(DEV + ".exists", true); put(DEV + ".hasDrumPads", true); put("host.createTransport.tempo.value", 120.0);
        put("host.createTransport.timeSignature.numerator", 4); put("host.createTransport.timeSignature.denominator", 4);
        for (Node n : new ArrayList<>(nodes.values())) if (n.path.startsWith("set:")) n.tell();
        System.out.println("READY");
      } catch (Throwable t) { t.printStackTrace(System.out); }
    }).get();
    final BufferedReader in = new BufferedReader(new InputStreamReader(System.in));
    for (String line; (line = in.readLine()) != null; ) { final String l = line; MAIN.submit(() -> { try { command(l); } catch (Throwable t) { t.printStackTrace(System.out); } System.out.flush(); }); }
    System.exit(0);
  }
}

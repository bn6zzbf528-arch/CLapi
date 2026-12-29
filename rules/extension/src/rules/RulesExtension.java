package rules;

import com.bitwig.extension.controller.ControllerExtension;
import com.bitwig.extension.controller.api.Clip;
import com.bitwig.extension.controller.api.ClipLauncherSlotBank;
import com.bitwig.extension.controller.api.ControllerHost;
import com.bitwig.extension.controller.api.CursorTrack;
import com.bitwig.extension.controller.api.Device;
import com.bitwig.extension.controller.api.DeviceBank;
import com.bitwig.extension.controller.api.DrumPad;
import com.bitwig.extension.controller.api.DrumPadBank;
import com.bitwig.extension.controller.api.NoteStep;
import com.bitwig.extension.controller.api.SettableEnumValue;
import com.bitwig.extension.controller.api.SettableRangedValue;
import com.bitwig.extension.controller.api.Settings;
import com.bitwig.extension.controller.api.TimeSignatureValue;
import com.bitwig.extension.controller.api.Transport;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Augen und Haende der Regeln in Bitwig. Hier wird nichts gerechnet: gemeldet
 * wird, was im gewaehlten Clip und in der Drum Machine steht, geschrieben wird,
 * was das Plugin schickt. Die Zeilen sind in docs/PROTOKOLL.md beschrieben.
 */
public class RulesExtension extends ControllerExtension {
  static final int PADS = 16, STEPS = 192, SCENES = 64, DEVICES = 8, TICK_MS = 15;
  private static final int QUIET_TICKS = 8;       // so lange muss nach einem Clipwechsel Ruhe sein

  private final Link link = new Link();
  private CursorTrack track;
  private Clip clip;
  private ClipLauncherSlotBank slots;
  private TimeSignatureValue meter;
  private Transport transport;
  private final Device[] devices = new Device[DEVICES];
  private final DrumPadBank[] pads = new DrumPadBank[DEVICES];

  private final String[] cell = new String[PADS * STEPS];      // "" = leer, sonst "Velocity Dauer"
  private final boolean[] dirty = new boolean[PADS * STEPS];
  private final Map<String, String> sent = new LinkedHashMap<>();   // zuletzt gemeldete Zeile je Thema
  private final Map<String, String> options = new LinkedHashMap<>();
  private int gen = 0, quiet = 0, firstPad = 36, shownPad = -1, playing = -1;
  private boolean ready = false, running = true;
  private String clipKey = "";
  private double shownLength = 0;

  protected RulesExtension(RulesDefinition d, ControllerHost host) { super(d, host); }

  @Override public void init() {
    final ControllerHost host = getHost();
    java.util.Arrays.fill(cell, "");
    track = host.createCursorTrack("rules", "Rules", 0, SCENES, true);
    track.name().markInterested();
    track.exists().markInterested();
    track.position().markInterested();
    slots = track.clipLauncherSlotBank();
    for (int i = 0; i < SCENES; ++i) {
      slots.getItemAt(i).isSelected().markInterested();
      slots.getItemAt(i).hasContent().markInterested();
    }

    clip = track.createLauncherCursorClip("rules", "Rules", STEPS, PADS);
    clip.setStepSize(.25);
    clip.exists().markInterested();
    clip.getLoopLength().markInterested();
    clip.isLoopEnabled().markInterested();
    clip.clipLauncherSlot().sceneIndex().markInterested();
    clip.clipLauncherSlot().name().markInterested();
    clip.addNoteStepObserver(this::noteChanged);
    clip.playingStep().addValueObserver(s -> playing = s);

    final DeviceBank bank = track.createDeviceBank(DEVICES);
    for (int d = 0; d < DEVICES; ++d) {
      devices[d] = bank.getItemAt(d);
      devices[d].exists().markInterested();
      devices[d].hasDrumPads().markInterested();
      pads[d] = devices[d].createDrumPadBank(PADS);
      pads[d].scrollPosition().markInterested();
      for (int i = 0; i < PADS; ++i) {
        final DrumPad p = pads[d].getItemAt(i);
        p.exists().markInterested();
        p.name().markInterested();
      }
    }

    transport = host.createTransport();
    transport.isPlaying().markInterested();
    transport.tempo().value().markInterested();
    meter = transport.timeSignature();
    meter.numerator().markInterested();
    meter.denominator().markInterested();

    settings();
    final int port = link.open();
    if (port < 0) host.errorln("Rules: no free port, the plugin window cannot connect");
    else host.println("Rules " + RulesDefinition.VERSION + " is listening for the plugin on port " + port);
    host.scheduleTask(this::tick, TICK_MS);
  }

  @Override public void exit() { running = false; link.close(); }
  @Override public void flush() {}

  // --- Einstellungen: was man beim Spielen probiert, liegt im Projekt; der Look in den Preferences ---

  private void settings() {
    final Settings project = getHost().getDocumentState(), look = getHost().getPreferences();
    number(project, "lowest", "Velocity", "Lowest velocity", 1, 30, 1, "", 1);
    choice(project, "seat", "Rules", "When two notes meet", "Louder wins", "Guest wins", "Own wins");
    choice(project, "apply", "Rules", "Apply", "With the rules above", "Only this rule");
    choice(project, "settled", "Rules", "Applied guests", "Count in the new lane", "Stay uncounted");
    choice(project, "changed", "Rules", "Notes a rule has changed", "Count for the next rule", "Are taken");
    choice(project, "targets", "Rules", "Move offers", "Pads with a sound", "All pads");
    choice(project, "show", "Pattern", "Show pads", "All", "With a sound", "In use");
    choice(project, "grow", "Pattern", "When it gets longer", "Repeat", "Leave empty");
    project.getNumberSetting("First pad (36 = C1)", "Pattern", 0, 112, 1, "", 36).addRawValueObserver(v -> {
      firstPad = (int) Math.round(v);
    });

    number(look, "lightHue", "Look", "Light: hue", 180, 250, 1, "deg", 211);
    number(look, "lightLevel", "Look", "Light: brightness", 20, 70, 1, "%", 41);
    number(look, "darkHue", "Look", "Dark: hue", 180, 250, 1, "deg", 211);
    number(look, "darkLevel", "Look", "Dark: brightness", 5, 50, 1, "%", 28);
    number(look, "gradient", "Look", "Gradient: strength", 0, 40, 1, "", 15);
    number(look, "angle", "Look", "Gradient: angle", 0, 90, 1, "deg", 40);
    number(look, "corners", "Look", "Corners", 0, 20, 1, "px", 8);
    number(look, "lineOpacity", "Look", "Line: opacity", 0, 100, 1, "%", 23);
    number(look, "lineWidth", "Look", "Line: width", 1, 8, 1, "px", 2);
    number(look, "laneOpacity", "Look", "Lane: opacity", 0, 60, 1, "%", 25);
    number(look, "laneFade", "Look", "Lane: soft edge", 0, 10, 1, "px", 1);
    choice(look, "playhead", "Playhead", "Playhead", "Bar", "Line");
    number(look, "playheadOpacity", "Playhead", "Playhead: opacity", 5, 100, 1, "%", 20);
    number(look, "playheadShift", "Playhead", "Playhead: later (+) or earlier (-)", -150, 150, 1, "ms", 0);
  }

  private void choice(Settings s, String key, String category, String label, String... names) {
    final SettableEnumValue v = s.getEnumSetting(label, category, names, names[0]);
    options.put(key, "0");
    v.addValueObserver(n -> { for (int i = 0; i < names.length; ++i) if (names[i].equals(n)) options.put(key, "" + i); });
  }
  private void number(Settings s, String key, String category, String label, double min, double max, double step, String unit, double start) {
    final SettableRangedValue v = s.getNumberSetting(label, category, min, max, step, unit, start);
    options.put(key, "" + Math.round(start));
    v.addRawValueObserver(x -> options.put(key, "" + Math.round(x)));
  }

  // --- Bitwig meldet -----------------------------------------------------------------------------

  private static String describe(NoteStep s) {
    return s == null || s.state() != NoteStep.State.NoteOn ? ""
        : Math.max(1, Math.round(s.velocity() * 127)) + " " + String.format(Locale.ROOT, "%.4f", s.duration());
  }

  private void noteChanged(NoteStep s) {
    final int i = s.y() * STEPS + s.x();
    if (s.x() < 0 || s.x() >= STEPS || s.y() < 0 || s.y() >= PADS) return;
    if (s.channel() != 0) return;
    final String now = describe(s);
    if (now.equals(cell[i])) return;
    cell[i] = now;
    dirty[i] = true;
    if (!ready) quiet = 0;
  }

  private String key() {
    if (!clip.exists().get()) return "-";
    return track.position().get() + "/" + track.name().get() + "/" + clip.clipLauncherSlot().sceneIndex().get();
  }

  private void tick() {
    if (!running) return;
    try {
      if (shownPad != firstPad) {                 // nicht in init(): dort darf man Bitwig noch nichts verstellen
        shownPad = firstPad;
        clip.scrollToKey(firstPad);
        for (DrumPadBank b : pads) b.scrollPosition().set(firstPad);
        clipKey = "";                             // andere Tasten = anderer Inhalt
      }
      final String k = key();
      if (!k.equals(clipKey)) { clipKey = k; ++gen; ready = false; quiet = 0; link.send("W"); }
      if (!ready && clip.getLoopLength().get() != shownLength) { shownLength = clip.getLoopLength().get(); quiet = 0; }
      for (String line; (line = link.in.poll()) != null; ) command(line);
      if (!ready && ++quiet >= QUIET_TICKS) { ready = true; snapshot(null); }
      for (Link.Client c : link.clients) if (c.fresh) { c.fresh = false; greet(c); }
      report();
    } catch (RuntimeException e) {
      getHost().errorln("Rules: " + e);
    }
    getHost().scheduleTask(this::tick, TICK_MS);
  }

  private void report() {
    topic("T", "T " + (drums() >= 0 ? 1 : 0) + " " + (track.exists().get() ? clean(track.name().get()) : ""));
    final int d = drums();
    for (int i = 0; i < PADS; ++i) {
      final DrumPad p = d < 0 ? null : pads[d].getItemAt(i);
      final boolean there = p != null && p.exists().get();
      topic("P" + i, "P " + i + " " + (there ? 1 : 0) + " " + (there ? clean(p.name().get()) : ""));
    }
    topic("M", "M " + meter.numerator().get() + " " + meter.denominator().get());
    topic("B", "B " + String.format(Locale.ROOT, "%.3f", transport.tempo().value().getRaw()));
    topic("X", "X " + (transport.isPlaying().get() ? playing : -1));
    for (Map.Entry<String, String> o : options.entrySet()) topic("O" + o.getKey(), "O " + o.getKey() + " " + o.getValue());
    if (!ready) return;
    topic("L", length());
    for (int i = 0; i < dirty.length; ++i) if (dirty[i]) { dirty[i] = false; link.send(note(i)); }
  }

  private int drums() {
    for (int d = 0; d < DEVICES; ++d) if (devices[d].exists().get() && devices[d].hasDrumPads().get()) return d;
    return -1;
  }
  private String length() { return "L " + gen + " " + String.format(Locale.ROOT, "%.4f", clip.getLoopLength().get()); }
  private String note(int i) { return "N " + gen + " " + i / STEPS + " " + i % STEPS + " " + (cell[i].isEmpty() ? "0 0" : cell[i]); }
  private static String clean(String s) { return s == null ? "" : s.replace('\n', ' ').replace('\r', ' ').trim(); }

  /** Zustaende gehen nur bei Aenderung auf die Leitung. */
  private void topic(String key, String line) {
    if (line.equals(sent.put(key, line))) return;
    link.send(line);
  }

  private void greet(Link.Client c) {
    c.send("H 1 " + RulesDefinition.VERSION);
    for (Map.Entry<String, String> e : sent.entrySet()) if (!e.getKey().equals("L")) c.send(e.getValue());
    if (ready) snapshot(c);
  }

  /** Der ganze Clip am Stueck; nur fuer einen Neuen oder fuer alle (null). */
  private void snapshot(Link.Client one) {
    final boolean there = clip.exists().get();
    final StringBuilder b = new StringBuilder();
    b.append("C ").append(gen).append(there ? " 1 " : " 0 ").append(there ? clip.clipLauncherSlot().sceneIndex().get() : -1);
    b.append(' ').append(there ? clean(clip.clipLauncherSlot().name().get()) : "");
    if (there) {
      sent.put("L", length());
      b.append('\n').append(length());
      for (int i = 0; i < cell.length; ++i) {
        if (one == null) { dirty[i] = false; cell[i] = describe(clip.getStep(0, i % STEPS, i / STEPS)); }   // der Clip hat das letzte Wort
        if (!cell[i].isEmpty()) b.append('\n').append(note(i));
      }
    }
    b.append("\nE ").append(gen);
    if (one != null) one.send(b.toString()); else link.send(b.toString());
  }

  // --- Das Plugin schreibt ----------------------------------------------------------------------------

  private void command(String line) {
    final String[] a = line.split(" ");
    try {
      switch (a[0]) {
        case "S": {                                              // S gen pad schritt velocity dauer
          if (!current(a[1])) return;
          final int y = Integer.parseInt(a[2]), x = Integer.parseInt(a[3]), v = Integer.parseInt(a[4]);
          if (x < 0 || x >= STEPS || y < 0 || y >= PADS) return;
          if (v <= 0) { clip.clearStep(x, y); return; }
          final double dur = Math.max(.01, Double.parseDouble(a[5]));
          final NoteStep now = clip.getStep(0, x, y);
          if (now != null && now.state() == NoteStep.State.NoteOn && Math.abs(now.duration() - dur) < .001) now.setVelocity(Math.min(127, v) / 127.0);
          else clip.setStep(x, y, Math.min(127, v), dur);      // sonst blieben Chance, Pan und Co. der Note nicht erhalten
          return;
        }
        case "L":                                                // L gen viertel
          if (!current(a[1])) return;
          if (!clip.isLoopEnabled().get()) clip.isLoopEnabled().set(true);
          clip.getLoopLength().set(Double.parseDouble(a[2]));
          return;
        case "A":                                                // A viertel: Clip im gewaehlten leeren Slot anlegen
          for (int i = 0; i < SCENES; ++i) {
            if (!slots.getItemAt(i).isSelected().get() || slots.getItemAt(i).hasContent().get()) continue;
            slots.createEmptyClip(i, Math.max(1, (int) Math.ceil(Double.parseDouble(a[1]))));
            slots.select(i);
            return;
          }
          return;
        default:
      }
    } catch (RuntimeException e) {
      getHost().errorln("Rules: cannot read \"" + line + "\"");
    }
  }
  private boolean current(String g) { return ready && clip.exists().get() && Integer.parseInt(g) == gen; }
}

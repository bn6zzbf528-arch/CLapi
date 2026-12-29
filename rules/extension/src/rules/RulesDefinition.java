package rules;

import com.bitwig.extension.api.PlatformType;
import com.bitwig.extension.controller.AutoDetectionMidiPortNamesList;
import com.bitwig.extension.controller.ControllerExtension;
import com.bitwig.extension.controller.ControllerExtensionDefinition;
import com.bitwig.extension.controller.api.ControllerHost;
import java.util.UUID;

/** So meldet sich die Extension bei Bitwig an: Settings - Controllers - Add - Rules. */
public class RulesDefinition extends ControllerExtensionDefinition {
  static final String VERSION = "0.2";
  private static final UUID ID = UUID.fromString("5b0c1c52-0d3e-4f0b-9b52-6a1f0c7e9a41");

  @Override public String getName() { return "Rules"; }
  @Override public String getAuthor() { return "Rules"; }
  @Override public String getVersion() { return VERSION; }
  @Override public UUID getId() { return ID; }
  @Override public int getRequiredAPIVersion() { return 18; }
  @Override public String getHardwareVendor() { return "Rules"; }
  @Override public String getHardwareModel() { return "Rules"; }
  @Override public int getNumMidiInPorts() { return 0; }
  @Override public int getNumMidiOutPorts() { return 0; }
  @Override public void listAutoDetectionMidiPortNames(AutoDetectionMidiPortNamesList list, PlatformType platform) {}
  @Override public ControllerExtension createInstance(ControllerHost host) { return new RulesExtension(this, host); }
}

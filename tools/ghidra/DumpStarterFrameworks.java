// Offline evidence only. Select by symbol names; never reuse addresses from another core.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
import java.io.File;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;

public class DumpStarterFrameworks extends GhidraScript {
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 1) throw new IllegalArgumentException("Expected an evidence output directory");
        File directory = new File(args[0]);
        if (!directory.isDirectory() && !directory.mkdirs()) throw new IllegalStateException("Cannot create output directory");
        DecompInterface decompiler = new DecompInterface();
        int matched = 0;
        try (PrintWriter index = new PrintWriter(new File(directory, "framework-symbols.tsv"), StandardCharsets.UTF_8)) {
            if (!decompiler.openProgram(currentProgram)) throw new IllegalStateException("Cannot open decompiler");
            index.println("address\tname\tdecompile_status");
            for (Function function : currentProgram.getFunctionManager().getFunctions(true)) {
                if (monitor.isCancelled()) break;
                String name = function.getName(true);
                if (!name.contains("LittleSunflower") && !name.contains("PlantPeashooter") &&
                    !name.contains("PlantPotatoMine")) continue;
                ++matched;
                String status = "indexed";
                // Preserve all names; focus initial decompilation on the custom producer.
                if (name.contains("LittleSunflower")) {
                    var result = decompiler.decompileFunction(function, 20, monitor);
                    status = result.decompileCompleted() ? "decompiled" : "incomplete";
                    File output = new File(directory, function.getEntryPoint().toString() + ".c.txt");
                    try (PrintWriter body = new PrintWriter(output, StandardCharsets.UTF_8)) {
                        body.println("// " + name + " at " + function.getEntryPoint());
                        body.println(result.decompileCompleted() ? result.getDecompiledFunction().getC() : result.getErrorMessage());
                    }
                }
                index.println(function.getEntryPoint() + "\t" + name + "\t" + status);
            }
        } finally {
            decompiler.dispose();
        }
        println("Starter framework symbols indexed: " + matched);
    }
}

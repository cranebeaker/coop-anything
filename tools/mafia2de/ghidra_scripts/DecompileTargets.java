import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import java.io.BufferedReader;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

/**
 * Decompile functions into readable C and write them to disk.
 *
 * This is the part the Python tooling cannot do: xref.py finds that a
 * string is referenced from 0x1401260d2, and only a decompiler shows what
 * the surrounding function actually does.
 *
 * Usage:
 *   DecompileTargets.java <addresses.txt> <out-dir> [timeout-seconds]
 *
 * addresses.txt holds one address per line, either as a hex number
 * (0x1401260d2) or as a plain Ghidra address (1401260d2). Lines starting
 * with # are comments. For each address the function that contains it is
 * decompiled and written to <out-dir>/<program>_<address>.c
 *
 * Ghidra 12.1.4 API notes:
 *   - DecompInterface.decompileFunction(Function, int timeoutSecs, TaskMonitor)
 *   - DecompileResults.getDecompiledFunction().getC()
 */
public class DecompileTargets extends GhidraScript {

    private DecompInterface decomp;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("usage: DecompileTargets.java <addresses.txt> <out-dir> [timeout-seconds]");
            return;
        }
        String addrFile = args[0];
        String outDir = args[1];
        int timeout = args.length > 2 ? Integer.parseInt(args[2]) : 60;

        Files.createDirectories(Paths.get(outDir));

        Set<Address> targets = new LinkedHashSet<>();
        try (BufferedReader r = new BufferedReader(new FileReader(addrFile))) {
            String line;
            while ((line = r.readLine()) != null) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith("#")) continue;
                int sp = line.indexOf(' ');
                if (sp > 0) line = line.substring(0, sp);
                try {
                    long v = Long.parseUnsignedLong(line.replace("0x", ""), 16);
                    targets.add(toAddr(v));
                } catch (NumberFormatException e) {
                    println("skipping unparsable address: " + line);
                }
            }
        }
        println("Decompiling " + targets.size() + " addresses");

        decomp = new DecompInterface();
        if (!decomp.openProgram(currentProgram)) {
            println("decompiler failed to open program: " + decomp.getLastMessage());
            return;
        }
        decomp.setSimplificationStyle("decompile");

        String prog = currentProgram.getName();
        int dot = prog.lastIndexOf('.');
        if (dot > 0) prog = prog.substring(0, dot);
        prog = prog.replace(' ', '_');

        int ok = 0;
        int failed = 0;
        for (Address addr : targets) {
            monitor.checkCancelled();
            Function func = getFunctionContaining(addr);
            if (func == null) {
                func = getFunctionAt(addr);
            }
            if (func == null) {
                println("no function at " + addr);
                failed++;
                continue;
            }

            DecompileResults res = decomp.decompileFunction(func, timeout, monitor);
            if (!res.decompileCompleted() || res.getDecompiledFunction() == null) {
                println("decompile failed for " + func.getName() + ": "
                        + (res.getErrorMessage() != null ? res.getErrorMessage() : "unknown"));
                failed++;
                continue;
            }

            String c = res.getDecompiledFunction().getC();
            String name = prog + "_" + func.getEntryPoint().toString().replace(":", "_") + ".c";
            try (PrintWriter out = new PrintWriter(new FileWriter(Paths.get(outDir, name).toString()))) {
                out.println("/* " + func.getName() + " @ " + func.getEntryPoint() + " */");
                out.println(c);
            }
            ok++;
        }

        decomp.dispose();
        println("decompiled ok: " + ok + ", failed: " + failed);
        println("output: " + outDir);
    }
}

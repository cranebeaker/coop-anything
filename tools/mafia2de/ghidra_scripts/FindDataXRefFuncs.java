import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.LinkedHashSet;
import java.util.Set;

/**
 * Decompile every function that reads or writes a global variable.
 *
 * The M0 experiment needs to know where the engine sends its log output.
 * FUN_140a60100 appends to a ring buffer in .data; the function that
 * flushes that buffer shows the destination, which is the channel the
 * M0 marker can use to prove that a script really ran.
 *
 * Usage:
 *   FindDataXRefFuncs.java <out-dir> <addr> [<addr> ...]
 */
public class FindDataXRefFuncs extends GhidraScript {

    private DecompInterface decomp;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("usage: FindDataXRefFuncs.java <out-dir> <addr> [<addr> ...]");
            return;
        }
        String outDir = args[0];
        Files.createDirectories(Paths.get(outDir));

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

        for (int a = 1; a < args.length; a++) {
            Address target = toAddr(args[a]);
            println("references to " + target);
            Set<Address> funcAddrs = new LinkedHashSet<>();
            ReferenceIterator it = currentProgram.getReferenceManager()
                    .getReferencesTo(target);
            while (it.hasNext()) {
                Reference ref = it.next();
                Function f = getFunctionContaining(ref.getFromAddress());
                if (f == null) {
                    println("  ref at " + ref.getFromAddress()
                            + " is not inside a function");
                    continue;
                }
                funcAddrs.add(f.getEntryPoint());
                println("  used by " + f.getName() + " @ " + f.getEntryPoint());
            }
            for (Address fa : funcAddrs) {
                Function f = getFunctionAt(fa);
                if (f == null) continue;
                DecompileResults res = decomp.decompileFunction(f, 90, monitor);
                if (!res.decompileCompleted() || res.getDecompiledFunction() == null) {
                    println("  decompile failed for " + f.getName());
                    continue;
                }
                String name = "xref_" + prog + "_data_" + args[a] + "_"
                        + fa.toString().replace(":", "_") + ".c";
                try (PrintWriter out = new PrintWriter(new FileWriter(
                        Paths.get(outDir, name).toString()))) {
                    out.println("/* " + f.getName() + " @ " + f.getEntryPoint()
                            + " uses data " + args[a] + " */");
                    out.println(res.getDecompiledFunction().getC());
                }
                println("  wrote " + name);
            }
        }

        decomp.dispose();
        println("done");
    }
}

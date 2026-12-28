// voyabon-cli - help text.
#include "cli_internal.hpp"

#include <iostream>

namespace voyabon::cli {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>                  Validate a project tree\n";
    std::cout << "  voyabon init <dir> [--name NAME]                 Scaffold a minimal playable "
                 "project\n";
    std::cout << "  voyabon schema [--kind K]                        Export JSON Schema\n";
    std::cout
        << "                                                   (api|project|card|match_config|"
           "deck|effect|asset|template|duel|duel_effect|campaign|all)\n";
    std::cout << "  voyabon compile <project-path>                   Compile cards/*.dsl into "
                 "cards/*.json\n";
    std::cout << "  voyabon lsp [--project PATH]                     Language server over stdio "
                 "(cards/*.dsl)\n";
    std::cout << "  voyabon check <project-path> [--no-compile] [--no-simulate]\n";
    std::cout << "                                                   Build-play-read-fix loop\n";
    std::cout << "  voyabon run <project-path>                      Play the CardForge duel\n";
    std::cout << "  voyabon build <project-path> [--player PATH]    Package build/<project>/ "
                 "for the player\n";
    std::cout << "  voyabon archive <project-path> [--log PATH]     Archive one match to JSONL\n";
    std::cout << "  voyabon replay <log-path> --project <path> --match <id> --to-tick <N>\n";
    std::cout << "                                                   Seek a past tick\n";
    std::cout << "  voyabon replay-verify <log-path> --project <path> [--match <id>]\n";
    std::cout << "                                                   Verify per-tick checksums\n";
    std::cout << "  voyabon replay-diff <log-a> <log-b> --project <path>\n";
    std::cout
        << "                                                   [--match-a <id>] [--match-b <id>]\n";
    std::cout
        << "                                                   Find the first divergent tick\n";
    std::cout << "  voyabon simulate <project-path> --matches <N> [--jobs <J>] [--log PATH]\n";
    std::cout << "                                                   Headless mass-simulation\n";
    std::cout << "  voyabon balance <project-path> --matches <N> [--jobs <J>] [--baseline PATH]\n";
    std::cout << "                                                   [--report PATH] "
                 "[--log PATH]\n";
    std::cout << "                                                   Deterministic balance "
                 "report\n";
    std::cout << "  voyabon matchup <project-path> --matches <N> [--jobs <J>] [--decks all|a,b]\n";
    std::cout << "                                                   [--mirrors] "
                 "[--report PATH]\n";
    std::cout << "                                                   Seat-balanced matchup "
                 "matrix\n";
    std::cout << "  voyabon sensitivity <project-path> --matches <N> [--jobs <J>]\n";
    std::cout << "                                                   [--cards a,b]\n";
    std::cout << "                                                   One-card leave-out "
                 "sensitivity\n";
    std::cout << "  voyabon format-check <project> --deck ID [--format FILE]\n";
    std::cout << "                                                   Validate a deck against "
                 "meta format rules\n";
    std::cout << "  voyabon series <project> [--best-of N] [--seed SEED] [--format FILE]\n";
    std::cout << "                                                   [--sideboards FILE] Run a "
                 "best-of-N series\n";
    std::cout << "  voyabon sealed <project> [--seats N] [--packs N] [--cards N]\n";
    std::cout << "                                                   [--copies N] [--seed SEED] "
                 "Generate sealed pools\n";
    std::cout << "  voyabon draft <project> [--seats N] [--packs N] [--cards N]\n";
    std::cout << "                                                   [--copies N] [--seed SEED] "
                 "Run a deterministic draft\n";
    std::cout << "  voyabon tournament <project> [--best-of N] [--decks all|a,b]\n";
    std::cout << "                                                   [--seed SEED] [--format FILE] "
                 "Run a round-robin tournament\n";
    std::cout << "  voyabon index <project-path>                    Project-wide ID index and "
                 "broken references\n";
    std::cout << "  voyabon asset list <project-path>                List imported assets\n";
    std::cout << "  voyabon asset get <project-path> --id ID         Show one asset\n";
    std::cout << "  voyabon asset import <project-path> --source PATH [--id ID] [--tags a,b]\n";
    std::cout << "                                                   [--license TEXT] "
                 "[--source-note TEXT]\n";
    std::cout << "  voyabon asset update <project-path> --id ID [--tags a,b] [--license TEXT]\n";
    std::cout << "                                                   [--source-note TEXT] [--etag "
                 "ETAG]\n";
    std::cout << "  voyabon asset reimport <project-path> --id ID --source PATH [--etag ETAG]\n";
    std::cout << "  voyabon asset delete <project-path> --id ID [--force] [--etag ETAG]\n";
    std::cout
        << "  voyabon asset references <project-path> --id ID  Find card/template references\n";
    std::cout
        << "  voyabon asset thumbnail <project-path> --id ID [--size N]  Generate a thumbnail\n";
    std::cout << "  voyabon template list <project-path>             List card templates\n";
    std::cout << "  voyabon template get <project-path> --id ID      Show one card template\n";
    std::cout << "  voyabon template create <project-path> --file PATH\n";
    std::cout << "  voyabon template update <project-path> --file PATH [--etag ETAG]\n";
    std::cout << "  voyabon template delete <project-path> --id ID [--force] [--etag ETAG]\n";
    std::cout << "  voyabon template references <project-path> --id ID  Find card references\n";
    std::cout
        << "  voyabon token create <project-path> --name NAME (--role ROLE | --scopes LIST)\n";
    std::cout << "                                                   [--approval auto|queue] "
                 "[--state-dir PATH]\n";
    std::cout << "  voyabon token list <project-path> [--state-dir PATH]\n";
    std::cout << "  voyabon token revoke <project-path> --id ID [--state-dir PATH]\n";
    std::cout << "  voyabon service status <project-path> --token TOKEN [--socket PATH]\n";
    std::cout << "                                                   [--listen HOST:PORT]\n";
    std::cout << "  voyabon service shutdown <project-path> --token TOKEN [--socket PATH]\n";
    std::cout << "  voyabon service socket <project-path> [--socket PATH]\n";
    std::cout << "  voyabon service manifest                         Show service method scopes\n";
    std::cout << "  voyabon service call <project-path> --method NAME --token TOKEN\n";
    std::cout << "                                                   [--params JSON | "
                 "--params-file PATH]\n";
    std::cout << "                                                   [--socket PATH] [--listen "
                 "HOST:PORT]\n";
    std::cout
        << "                                                   Call one scoped service method\n";
    std::cout << "  voyabon diff <project-path> --token TOKEN --path PATH\n";
    std::cout << "                                                   [--from ETAG] [--to ETAG]\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout
        << "                                                   Diff sealed object revisions\n";
    std::cout << "  voyabon diff <project-path> --token TOKEN --left PATH --right PATH\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout << "                                                   Diff two project documents\n";
    std::cout << "  voyabon export --plaintext <project-path> --out DIR --token TOKEN\n";
    std::cout << "                                                   [--kind project|objects] "
                 "[--path PATH]\n";
    std::cout << "                                                   Export decrypted project "
                 "documents or objects\n";
    std::cout << "  voyabon merge <project-path> --base FILE --local FILE --remote FILE\n";
    std::cout << "                                                   Preview a local three-way "
                 "JSON merge\n";
    std::cout
        << "  voyabon merge <project-path> --base FILE --local FILE --path PATH --token TOKEN\n";
    std::cout
        << "                                                   Preview a service-backed merge\n";
    std::cout << "  voyabon history <project-path> [--path PATH | --asset ID]\n";
    std::cout << "                                                   [--limit N] [--before SEQ]\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout << "                                                   [--audit-log PATH]\n";
    std::cout << "                                                   [--token TOKEN "
                 "[--socket PATH]]\n";
    std::cout << "                                                   Review audit-backed document "
                 "change history\n";
    std::cout << "  voyabon approval list <project-path> [--state STATE] [--limit N]\n";
    std::cout << "                                                   --token TOKEN "
                 "[--socket PATH]\n";
    std::cout << "  voyabon approval get <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon approval approve <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon approval reject <project-path> <id> --token TOKEN [--reason TEXT]\n";
    std::cout << "  voyabon handoff list <project-path> --token TOKEN [--state STATE]\n";
    std::cout << "                                                   [--to-role ROLE] [--mine]\n";
    std::cout << "                                                   [--path PATH | --asset ID]\n";
    std::cout << "                                                   [--limit N] [--before SEQ]\n";
    std::cout << "                                                   List role handoffs\n";
    std::cout << "  voyabon handoff get <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon handoff create <project-path> --kind KIND --id ID\n";
    std::cout
        << "                                                   --to-role ROLE --token TOKEN\n";
    std::cout << "                                                   [--note TEXT] [--etag ETAG]\n";
    std::cout << "  voyabon handoff accept|decline|complete <project-path> <id>\n";
    std::cout << "                                                   --token TOKEN [--note TEXT]\n";
    std::cout << "                                                   [--force]\n";
    std::cout << "  voyabon handoff cancel <project-path> <id> --token TOKEN [--note TEXT]\n";
    std::cout << "                                                   Advance or close a handoff\n";
    std::cout << "  voyabon skills list [--project PATH] [--root PATH]\n";
    std::cout << "                                                   List Agent Skills\n";
    std::cout << "  voyabon skills get <name> [--project PATH] [--root PATH]\n";
    std::cout << "                                                   Show one Agent Skill\n";
    std::cout << "  voyabon skills validate [--project PATH] [--root PATH]\n";
    std::cout << "                                                   Validate all visible skills\n";
    std::cout << "  voyabon eval list <suite.json>                   List eval tasks\n";
    std::cout << "  voyabon eval run <suite.json> [--transcripts PATH]\n";
    std::cout << "                                                   [--project PATH] "
                 "[--skills-root PATH]\n";
    std::cout << "                                                   Run transcript-based evals\n";
    std::cout << "  voyabon code search <project-path> [--query TEXT]\n";
    std::cout
        << "                                                   [--kinds methods,schemas,docs]\n";
    std::cout << "                                                   [--limit N] [--docs PATH]\n";
    std::cout
        << "                                                   Search the API manifest and docs\n";
    std::cout << "  voyabon code sdk [--format js|ts]                Generate the code-mode SDK\n";
    std::cout << "  voyabon code run <project-path> (--script TEXT | --script-file PATH)\n";
    std::cout << "                                                   --token TOKEN\n";
    std::cout << "                                                   [--socket PATH]\n";
    std::cout << "                                                   [--max-calls N] "
                 "[--timeout-ms N]\n";
    std::cout << "                                                   Execute a scoped code-mode "
                 "script\n";
    std::cout << "  voyabon --help                                   Show this help\n";
}

}  // namespace voyabon::cli

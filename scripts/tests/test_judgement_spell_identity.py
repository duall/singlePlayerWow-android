import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches/azerothcore-android/0032-judgement-unmodified-spell-identities.patch"


def fragments(after):
    hunks = re.split(r"^@@ .*?@@.*\n", PATCH.read_text(), flags=re.M)[1:]
    return ["\n".join(line[1:] for line in hunk.splitlines()
                      if line.startswith((" ", "+" if after else "-")))
            for hunk in hunks]


class JudgementSpellIdentityTest(unittest.TestCase):
    def test_patch_application_and_reuse(self):
        if not shutil.which("git"):
            self.skipTest("Git unavailable")
        relative = Path("src/server/scripts/Spells/spell_paladin.cpp")
        configured = os.environ.get("BYGDOK_CORE_SOURCE")
        original = ((Path(configured) / relative).read_text() if configured else
                    "\n".join(fragments(False)) + "\n")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / relative
            source.parent.mkdir(parents=True)
            source.write_text(original)
            subprocess.run(["git", "init", "-q", directory], check=True)
            for arguments in ([], ["--reverse", "--check"], ["--reverse"]):
                subprocess.run(["git", "apply", "--ignore-space-change", *arguments, str(PATCH)],
                               cwd=root, check=True)
            self.assertEqual(source.read_text(), original)

    def test_encoded_ids_are_not_scaled(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++17 compiler unavailable")
        before, after = fragments(False), fragments(True)

        def resolver(fragment):
            return fragment[:fragment.index("\n        GetCaster()->CastSpell")]

        def command(fragment):
            return fragment[fragment.index("    void HandleDummy"):]

        source = r"""
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <list>
using uint32 = uint32_t;
enum SpellEffIndex { EFFECT_0, EFFECT_1, EFFECT_2 };
constexpr int SPELL_SPECIFIC_SEAL = 1;
struct Effect {
    int identity = 0;
    int CalcValue() const { return identity; }
};
struct SpellInfo {
    uint32 id = 0;
    int specific = SPELL_SPECIFIC_SEAL;
    Effect Effects[3];
    int GetSpellSpecific() const { return specific; }
};
struct AuraEffect {
    SpellInfo info;
    int scaled = 0;
    SpellEffIndex index = EFFECT_2;
    SpellInfo const* GetSpellInfo() const { return &info; }
    SpellEffIndex GetEffIndex() const { return index; }
    int GetAmount() const { return scaled; }
};
struct Unit {
    using AuraEffectList = std::list<AuraEffect const*>;
    uint32 cast = 0;
    void CastSpell(Unit*, SpellInfo const* spell, bool, void*) { cast = spell->id; }
};
struct SpellManager {
    SpellInfo result;
    SpellInfo const* GetSpellInfo(uint32 id) {
        if (!id) return nullptr;
        result.id = id;
        return &result;
    }
} manager;
auto sSpellMgr = &manager;
uint32 ResolveOld(Unit::AuraEffectList const& auras) {
    uint32 spellId2 = 54158;
OLD_RESOLVER
    return spellId2;
}
uint32 ResolveNew(Unit::AuraEffectList const& auras) {
    uint32 spellId2 = 54158;
NEW_RESOLVER
    return spellId2;
}
struct Command {
    SpellInfo info;
    Unit caster, target;
    bool hasTarget = true;
    int scaled = 0;
    Unit* GetCaster() { return &caster; }
    Unit* GetHitUnit() { return hasTarget ? &target : nullptr; }
    SpellInfo const* GetSpellInfo() { return &info; }
    int GetEffectValue() { return scaled; }
NEW_COMMAND
};
int main() {
    AuraEffect seal;
    seal.info.Effects[EFFECT_2].identity = 20425;
    seal.scaled = int(20425 * 0.94f);
    assert(seal.scaled == 19199);
    assert(ResolveOld({&seal}) == 19199);
    seal.info.Effects[EFFECT_2].identity = 20187;
    seal.scaled = int(20187 * 0.94f);
    assert(seal.scaled == 18975);
    assert(ResolveOld({&seal}) == 18975);

    // Every Judgement uses this seal resolver; actual damage stays in the triggered spell.
    for (int id : {20425, 20187, 31804, 53733})
        for (int adjustment = -100; adjustment <= 100; ++adjustment) {
            seal.info.Effects[EFFECT_2].identity = id;
            seal.scaled = int(id * (1.0f + adjustment / 100.0f));
            assert(ResolveNew({&seal}) == uint32(id));
        }
    assert(ResolveNew({}) == 54158);
    AuraEffect unrelated = seal;
    unrelated.info.specific = 0;
    assert(ResolveNew({&unrelated}) == 54158);
    unrelated = seal;
    unrelated.index = EFFECT_0;
    assert(ResolveNew({&unrelated}) == 54158);
    unrelated = seal;
    unrelated.info.Effects[EFFECT_2].identity = 0;
    assert(ResolveNew({&unrelated}) == 54158);
    assert(ResolveNew({&unrelated, &seal}) == 53733);

    // Command has a second encoded ID: 20425 -> 20467.
    for (int adjustment = -100; adjustment <= 100; ++adjustment) {
        Command command;
        command.info.Effects[EFFECT_0].identity = 20467;
        command.scaled = int(20467 * (1.0f + adjustment / 100.0f));
        command.HandleDummy(EFFECT_0);
        assert(command.caster.cast == 20467);
    }
    Command missingTarget;
    missingTarget.hasTarget = false;
    missingTarget.HandleDummy(EFFECT_0);
    assert(missingTarget.caster.cast == 0);
    Command missingSpell;
    missingSpell.HandleDummy(EFFECT_0);
    assert(missingSpell.caster.cast == 0);
}
"""
        source = (source.replace("OLD_RESOLVER", resolver(before[0]))
                  .replace("NEW_RESOLVER", resolver(after[0]))
                  .replace("NEW_COMMAND", command(after[1])))
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "judgement.cpp"
            executable = Path(directory) / "judgement"
            path.write_text(source)
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()

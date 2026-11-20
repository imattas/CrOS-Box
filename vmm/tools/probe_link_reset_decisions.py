"""Compile pinned original decision functions with explicit synthetic host adapters.
Not a Google-kernel execution or hardware integration test. No images are opened.
"""
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SOURCES = {
    "downloads/link-drivers-ata-libata-core.c": "3a4adacfad3dafc34061afaa3d7c9f717077b47c9a63745da08e1f7ae6487247",
    "downloads/link-drivers-ata-libata-eh.c": "51b65c365476f477cbddfbf2332209213a562e1b4939753b253ca08438578f26",
}


def extract(path, name):
    raw = (ROOT / path).read_bytes()
    if hashlib.sha256(raw).hexdigest() != SOURCES[path]:
        raise RuntimeError("Pinned source mismatch: " + path)
    text = raw.decode()
    start = text.index("static int " + name + "(")
    end = text.index("\n}", start) + 2
    return text[start:end], text[:start].count("\n") + 1


def main():
    speed, speed_line = extract(next(iter(SOURCES)), "__sata_set_spd_needed")
    follow, follow_line = extract("downloads/link-drivers-ata-libata-eh.c", "ata_eh_followup_srst_needed")
    # Flags and port/link predicates below are explicit test inputs. Only the
    # two decision-function bodies come from the pinned original source.
    prelude = r"""
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <errno.h>
typedef uint32_t u32;
#define ATA_LFLAG_NO_SRST 1u
struct ata_port;
struct ata_link { struct ata_port *ap; u32 sata_spd_limit, sata_spd, flags; int offline; };
struct ata_port { struct ata_link link; int pmp; };
static int ata_is_host_link(struct ata_link *l){return l==&l->ap->link;}
static int ata_link_offline(struct ata_link *l){return l->offline;}
static int sata_pmp_supported(struct ata_port *p){return p->pmp;}
static unsigned fls(u32 x){unsigned n=0;while(x){n++;x>>=1;}return n;}
"""
    harness = r"""
int main(void){
 struct ata_port p={0};p.link.ap=&p;
 const u32 limits[]={UINT_MAX,1,1,1};
 const u32 controls[]={0,0x310,0,0x330};
 for(unsigned i=0;i<4;i++){
  p.link.sata_spd_limit=limits[i];u32 next=controls[i];
  int change=__sata_set_spd_needed(&p.link,&next);
  printf("speed %u %u %u\n",i,(unsigned)change,next);
 }
 for(unsigned i=0;i<5;i++){
  p.link.flags=i==1?ATA_LFLAG_NO_SRST:0;p.link.offline=i==2;p.pmp=i==4;
  printf("follow %u %u\n",i,(unsigned)ata_eh_followup_srst_needed(&p.link,i<3?-EAGAIN:0));
 }
 return 0;
}
"""
    generated = ROOT / "logs/link-reset-decision-probe.c"
    generated.parent.mkdir(exist_ok=True)
    generated.write_text(prelude + speed + "\n" + follow + harness)
    exe = ROOT / "vmm/build/link-reset-decision-probe.exe"
    subprocess.run(["clang", "-std=c17", "-O2", "-Wall", "-Wextra", "-Werror", str(generated), "-o", str(exe)], check=True)
    result = subprocess.run([str(exe)], check=True, capture_output=True, text=True, timeout=10)
    rows = [line.split() for line in result.stdout.splitlines()]
    expected = [["speed", "0", "0", "0"], ["speed", "1", "0", "784"],
                ["speed", "2", "1", "16"], ["speed", "3", "1", "784"],
                ["follow", "0", "1"], ["follow", "1", "0"], ["follow", "2", "0"],
                ["follow", "3", "0"], ["follow", "4", "1"]]
    if rows != expected:
        raise RuntimeError("Unexpected original-function decisions: " + result.stdout)
    report = {
        "kind": "original-source decision functions compiled with synthetic host adapters",
        "original_kernel_executed": False,
        "commit": "4e8877d9fb53d62ccb8f1be73f3d11452f6fb495",
        "sources_sha256": SOURCES,
        "functions": {"__sata_set_spd_needed": speed_line, "ata_eh_followup_srst_needed": follow_line},
        "generated_sha256": hashlib.sha256(generated.read_bytes()).hexdigest(),
        "speed_cases": ["unrestricted/reset SPD0", "Gen1 ceiling already selected", "Gen1 ceiling from SPD0", "Gen3 ceiling to Gen1"],
        "follow_cases": ["EAGAIN normal online", "EAGAIN NO_SRST", "EAGAIN offline", "success no PMP", "success PMP host link"],
        "observed_rows": rows,
        "limitations": "No MMIO, timing, reset transport, guest boot or physical board behavior exercised.",
    }
    output = ROOT / "logs/link-reset-decisions.json"
    output.write_text(json.dumps(report, indent=2) + "\n")
    print(result.stdout, end="")
    print(output)


if __name__ == "__main__":
    main()

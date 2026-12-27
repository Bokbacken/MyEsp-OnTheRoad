#include "otr_opl.h"

#include "audio/softsynth/opl/dbopl.h"

using OPL::DOSBox::DBOPL::Chip;

extern "C" {

void *otrOplCreate(uint32_t rate)
{
    OPL::DOSBox::DBOPL::InitTables();
    Chip *c = new Chip();
    c->Setup(rate);
    return c;
}

void otrOplWrite(void *chip, uint8_t reg, uint8_t val)
{
    if (chip) static_cast<Chip *>(chip)->WriteReg(reg, val);
}

void otrOplGenerate(void *chip, int32_t *out, int n)
{
    if (!chip) return;
    Chip *c = static_cast<Chip *>(chip);
    while (n > 0) {
        const int k = n > 256 ? 256 : n;
        c->GenerateBlock2(k, out);
        out += k;
        n -= k;
    }
}

void otrOplDestroy(void *chip)
{
    delete static_cast<Chip *>(chip);
}

}

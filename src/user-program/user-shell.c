int main(void)
{
    __asm__ volatile("mov %0, %%eax" : /* kosong */ : "r"(0xDEADBEEF));
    return 0;
}

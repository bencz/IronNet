namespace System.Runtime.CompilerServices
{
    public sealed class CompilationRelaxationsAttribute : Attribute
    {
        public int CompilationRelaxations { get; }
        
        public CompilationRelaxationsAttribute(int relaxations)
        {
            CompilationRelaxations = relaxations;
        }
    }
}

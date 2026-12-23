using System.Text;

namespace IronNet.ApiAudit;

// Rewrites the list of corlib files imported from dotnet/runtime in THIRD-PARTY-NOTICES.md: the bullet lines between
// the first blank line after the paragraph that starts with ListIntroduction and the next blank line.
internal static class ThirdPartyNotices
{
    private const string NoticesFile = "THIRD-PARTY-NOTICES.md";
    private const string ListIntroduction = "Files of the managed corlib";
    private const string LicenseMarker = "Licensed to the .NET Foundation";

    public static int Update(string repositoryRoot)
    {
        string noticesPath = Path.Combine(repositoryRoot, NoticesFile);
        string text = File.ReadAllText(noticesPath);
        int introduction = text.IndexOf(ListIntroduction, StringComparison.Ordinal);
        if (introduction < 0)
        {
            throw new InvalidDataException($"{noticesPath}: no paragraph starting with \"{ListIntroduction}\".");
        }

        int listStart = text.IndexOf("\n\n", introduction, StringComparison.Ordinal);
        int listEnd = listStart < 0 ? -1 : text.IndexOf("\n\n", listStart + 2, StringComparison.Ordinal);
        if (listEnd < 0)
        {
            throw new InvalidDataException($"{noticesPath}: the file list after \"{ListIntroduction}\" is not delimited by blank lines.");
        }

        string[] files = ImportedFiles(repositoryRoot);
        StringBuilder updated = new StringBuilder();
        updated.Append(text, 0, listStart + 2);
        updated.AppendJoin('\n', files.Select(file => $"- `{file}`"));
        updated.Append(text, listEnd, text.Length - listEnd);
        File.WriteAllText(noticesPath, updated.ToString());
        return files.Length;
    }

    // Repository-relative paths with forward slashes, ordered by their lowercase form so that '_' sorts before letters.
    private static string[] ImportedFiles(string repositoryRoot)
    {
        string corlib = Path.Combine(repositoryRoot, "corlib");
        return Directory.EnumerateFiles(corlib, "*.cs", SearchOption.AllDirectories)
            .Where(path => !IsBuildOutput(Path.GetRelativePath(corlib, path)))
            .Where(path => File.ReadAllText(path).Contains(LicenseMarker, StringComparison.Ordinal))
            .Select(path => Path.GetRelativePath(repositoryRoot, path).Replace(Path.DirectorySeparatorChar, '/'))
            .OrderBy(path => path.ToLowerInvariant(), StringComparer.Ordinal)
            .ThenBy(path => path, StringComparer.Ordinal)
            .ToArray();
    }

    private static bool IsBuildOutput(string corlibRelativePath)
    {
        string first = corlibRelativePath.Split(Path.DirectorySeparatorChar)[0];
        return first == "bin" || first == "obj";
    }
}

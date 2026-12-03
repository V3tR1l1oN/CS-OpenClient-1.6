using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class SetupBuilder : Form
{
    private readonly string project;
    private readonly Button build = new Button();
    private readonly Label status = new Label();
    private readonly ProgressBar progress = new ProgressBar();
    private readonly RichTextBox output = new RichTextBox();
    private bool building;

    [STAThread]
    private static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var directory = new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory);
        while (directory != null && !File.Exists(Path.Combine(directory.FullName, "tools", "build_setup.ps1")))
            directory = directory.Parent;
        if (directory == null)
        {
            MessageBox.Show("Запусти cs16.bat из папки исходного проекта.", "CS OpenClient 1.6",
                MessageBoxButtons.OK, MessageBoxIcon.Error);
            return;
        }
        Application.Run(new SetupBuilder(directory.FullName));
    }

    private SetupBuilder(string directory)
    {
        project = directory;
        Text = "CS OpenClient 1.6 — сборка";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        ClientSize = new Size(760, 500);
        MinimumSize = new Size(580, 400);
        StartPosition = FormStartPosition.CenterScreen;
        Font = new Font("Segoe UI", 10);
        BackColor = Color.FromArgb(23, 29, 25);
        ForeColor = Color.FromArgb(233, 239, 231);

        var layout = new TableLayoutPanel
        {
            Dock = DockStyle.Fill, Padding = new Padding(22), ColumnCount = 1, RowCount = 6
        };
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 46));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 34));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 42));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 49));
        Controls.Add(layout);
        layout.Controls.Add(new Label
        {
            Text = "CS OpenClient 1.6", Dock = DockStyle.Fill,
            Font = new Font("Segoe UI", 24, FontStyle.Bold), ForeColor = Color.FromArgb(184, 220, 151)
        }, 0, 0);
        layout.Controls.Add(new Label
        {
            Text = "Сборка x64 из исходников и упаковка в один установщик.", Dock = DockStyle.Fill
        }, 0, 1);
        status.Dock = DockStyle.Fill;
        status.Text = "Готов к сборке. Результат: dist\\CS OpenClient 1.6 Setup.exe";
        layout.Controls.Add(status, 0, 2);
        progress.Dock = DockStyle.Fill;
        progress.Margin = new Padding(0, 0, 0, 10);
        layout.Controls.Add(progress, 0, 3);

        output.Dock = DockStyle.Fill;
        output.ReadOnly = true;
        output.WordWrap = false;
        output.DetectUrls = false;
        output.Font = new Font("Consolas", 9);
        output.BackColor = Color.FromArgb(14, 18, 15);
        output.ForeColor = Color.FromArgb(218, 229, 214);
        output.BorderStyle = BorderStyle.None;
        layout.Controls.Add(output, 0, 4);

        build.Text = "Собрать установщик";
        build.AutoSize = true;
        build.MinimumSize = new Size(195, 36);
        build.Anchor = AnchorStyles.Right | AnchorStyles.Bottom;
        build.BackColor = Color.FromArgb(112, 153, 83);
        build.ForeColor = Color.FromArgb(12, 20, 10);
        build.FlatStyle = FlatStyle.Flat;
        build.Click += StartBuild;
        layout.Controls.Add(build, 0, 5);
        AcceptButton = build;
    }

    private async void StartBuild(object sender, EventArgs e)
    {
        building = true;
        build.Enabled = false;
        progress.Value = 0;
        output.Clear();
        status.Text = "Проверяю инструменты и игровые ресурсы…";
        try
        {
            int result = await Task.Run(() => RunBuild());
            status.Text = result == 0 ? "Готово: dist\\CS OpenClient 1.6 Setup.exe"
                : "Сборка завершилась с ошибкой. Подробности в журнале.";
        }
        catch (Exception error)
        {
            output.AppendText(error.Message + Environment.NewLine);
            status.Text = "Не удалось запустить сборку.";
        }
        finally
        {
            building = false;
            build.Enabled = true;
        }
    }

    private int RunBuild()
    {
        string script = Path.Combine(project, "tools", "build_setup.ps1");
        var start = new ProcessStartInfo("powershell.exe", "-NoProfile -ExecutionPolicy Bypass -File \"" + script + "\"")
        {
            WorkingDirectory = project, UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8
        };
        using (var process = new Process { StartInfo = start })
        {
            process.OutputDataReceived += (_, line) => ShowLine(line.Data);
            process.ErrorDataReceived += (_, line) => ShowLine(line.Data);
            process.Start();
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            process.WaitForExit();
            return process.ExitCode;
        }
    }

    private void ShowLine(string line)
    {
        if (line == null)
            return;
        BeginInvoke(new Action(() =>
        {
            if (line.StartsWith("@@progress ", StringComparison.Ordinal))
            {
                string[] fields = line.Split(new[] { ' ' }, 4);
                int step, total;
                if (fields.Length == 4 && int.TryParse(fields[1], out step) && int.TryParse(fields[2], out total)
                    && total > 0 && step >= 0 && step <= total)
                {
                    progress.Maximum = total;
                    progress.Value = step;
                    string phase = fields[3] == "Packaging" ? "Упаковка ресурсов" :
                        fields[3] == "Setup" ? "Сборка установщика" :
                        fields[3] == "Done" ? "Готово" : "Сборка: " + fields[3];
                    status.Text = string.Format("{0} / {1} — {2}", step, total, phase);
                    return;
                }
            }
            output.AppendText(line + Environment.NewLine);
            output.ScrollToCaret();
        }));
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (building && e.CloseReason == CloseReason.UserClosing)
        {
            status.Text = "Дождись окончания сборки перед закрытием окна.";
            e.Cancel = true;
        }
        base.OnFormClosing(e);
    }
}

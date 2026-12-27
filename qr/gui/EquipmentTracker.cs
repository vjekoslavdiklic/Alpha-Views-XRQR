// Equipment Tracker: one window for everything around the equipment cutouts. Adds STL models, switches the cutouts on for games,
// installs the headset app, runs QRTracker and the VR test, and shows what works and what to do next.
// The work is done by the programs next to it; this only runs them. Build with build.bat (the compiler that comes with Windows, so C# 5).
// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Equipment Tracker")]
[assembly: AssemblyProduct("Alpha Views XR equipment tracking")]
[assembly: AssemblyVersion("1.3.0.0")]
[assembly: TargetFramework(".NETFramework,Version=v4.5", FrameworkDisplayName = ".NET Framework 4.5")]

static class Look
{
	public static readonly Color Back = Color.FromArgb(240, 243, 246), Card = Color.White, Line = Color.FromArgb(214, 220, 227), Text = Color.FromArgb(27, 35, 44),
		Soft = Color.FromArgb(92, 104, 117), Blue = Color.FromArgb(20, 99, 196), Green = Color.FromArgb(22, 128, 61), Amber = Color.FromArgb(176, 92, 0),
		Red = Color.FromArgb(190, 38, 38), Grey = Color.FromArgb(158, 168, 179), Log = Color.FromArgb(22, 28, 36), LogText = Color.FromArgb(205, 214, 224);
	public static float Dpi = 1;
	public static int S(int v) { return (int)Math.Round(v * Dpi); }
	public static Font Font(float size, bool bold) { return new Font("Segoe UI", size, bold ? FontStyle.Bold : FontStyle.Regular, GraphicsUnit.Point); }
}

class FlatButton : Button
{
	bool main;
	public FlatButton(string text, bool main, Action click)
	{
		FlatStyle = FlatStyle.Flat;
		Text = text;
		AutoSize = true;
		AutoSizeMode = AutoSizeMode.GrowAndShrink;
		Padding = new Padding(Look.S(8), Look.S(3), Look.S(8), Look.S(3));
		Margin = new Padding(0, 0, Look.S(8), 0);
		Font = Look.Font(9.5f, false);
		UseVisualStyleBackColor = false;
		Main = main;
		Click += delegate { click(); };
	}
	public bool Main
	{
		get { return main; }
		set { main = value; Paint1(); }
	}
	protected override void OnEnabledChanged(EventArgs e) { base.OnEnabledChanged(e); Paint1(); }
	void Paint1()
	{
		BackColor = !Enabled ? Look.Back : main ? Look.Blue : Look.Card;
		ForeColor = main && Enabled ? Color.White : Look.Text;
		FlatAppearance.BorderColor = main && Enabled ? Look.Blue : Look.Grey;
		FlatAppearance.MouseOverBackColor = main ? Color.FromArgb(14, 80, 164) : Color.FromArgb(232, 238, 245);
	}
}

class Card : TableLayoutPanel
{
	public Card(string title)
	{
		Dock = DockStyle.Fill;
		BackColor = Look.Card;
		Padding = new Padding(Look.S(14), Look.S(10), Look.S(14), Look.S(10));
		Margin = new Padding(0, 0, 0, Look.S(12));
		ColumnCount = 1;
		ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
		DoubleBuffered = true;
		Add(new Label { Text = title, Font = Look.Font(11, true), ForeColor = Look.Text, AutoSize = true, Margin = new Padding(0, 0, 0, Look.S(6)) }, 0);
	}
	public void Add(Control c, float share) // share 0: as high as it needs to be
	{
		RowStyles.Add(share > 0 ? new RowStyle(SizeType.Percent, share) : new RowStyle(SizeType.AutoSize));
		RowCount = RowStyles.Count;
		Controls.Add(c, 0, RowStyles.Count - 1);
	}
	protected override void OnPaint(PaintEventArgs e)
	{
		base.OnPaint(e);
		using (var p = new Pen(Look.Line)) e.Graphics.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
	}
}

// A line with a coloured dot, a name, a sentence about its state, and buttons
class StateRow : TableLayoutPanel
{
	readonly Label name, detail;
	Color dot = Look.Grey;
	string mark = "";
	public StateRow(string title, params Control[] buttons)
	{
		Dock = DockStyle.Top;
		AutoSize = true;
		AutoSizeMode = AutoSizeMode.GrowAndShrink;
		BackColor = Look.Card;
		Margin = new Padding(0, Look.S(3), 0, Look.S(3));
		ColumnCount = 3;
		ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, Look.S(24)));
		ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
		ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
		RowStyles.Add(new RowStyle(SizeType.AutoSize));
		RowStyles.Add(new RowStyle(SizeType.AutoSize));
		RowCount = 2;
		DoubleBuffered = true;
		name = new Label { Text = title, Font = Look.Font(10, true), ForeColor = Look.Text, AutoSize = true, Margin = new Padding(0, Look.S(2), 0, 0) };
		detail = new Label { Font = Look.Font(9, false), ForeColor = Look.Soft, AutoSize = true, Margin = new Padding(0, 0, Look.S(8), Look.S(2)) };
		Controls.Add(name, 1, 0);
		Controls.Add(detail, 1, 1);
		if (buttons.Length > 0)
		{
			var f = new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, WrapContents = false, Anchor = AnchorStyles.Right, Margin = new Padding(0) };
			foreach (Control b in buttons) f.Controls.Add(b);
			Controls.Add(f, 2, 0);
			SetRowSpan(f, 2);
		}
	}
	public string Detail { get { return detail.Text; } }
	public void Set(Color colour, string sign, string text) // the sign says the same as the colour, for those who can't tell them apart
	{
		if (dot != colour || mark != sign) { dot = colour; mark = sign; Invalidate(); }
		if (detail.Text != text) detail.Text = text;
	}
	protected override void OnPaint(PaintEventArgs e)
	{
		base.OnPaint(e);
		e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
		int d = Look.S(15), y = name.Top + (name.Height - d) / 2;
		using (var b = new SolidBrush(dot)) e.Graphics.FillEllipse(b, 1, y, d, d);
		using (var p = new Pen(Color.White, Look.Dpi * 1.8f))
		{
			float x = 1, u = d / 15f;
			if (mark == "ok") e.Graphics.DrawLines(p, new[] { new PointF(x + 4 * u, y + 7.8f * u), new PointF(x + 6.6f * u, y + 10.4f * u), new PointF(x + 11 * u, y + 5 * u) });
			else if (mark == "!") { e.Graphics.DrawLine(p, x + 7.5f * u, y + 3.4f * u, x + 7.5f * u, y + 8.6f * u); e.Graphics.DrawLine(p, x + 7.5f * u, y + 10 * u, x + 7.5f * u, y + 11.8f * u); }
			else if (mark == "...") for (int i = 0; i < 3; ++i) e.Graphics.FillEllipse(Brushes.White, x + (3.2f + 3.4f * i) * u, y + 6.6f * u, 2 * u, 2 * u);
		}
	}
	protected override void OnSizeChanged(EventArgs e)
	{
		base.OnSizeChanged(e);
		int[] w = GetColumnWidths();
		if (w.Length > 1 && w[1] > 40) { var m = new Size(w[1] - Look.S(8), 0); if (detail.MaximumSize != m) detail.MaximumSize = m; }
	}
}

// Shows a model standing on the desk. Drag to look around.
class Preview : Control
{
	Model model;
	float yaw = 0.6f, pitch = 0.45f;
	Point last;
	public Preview() { DoubleBuffered = true; SetStyle(ControlStyles.ResizeRedraw | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint, true); Cursor = Cursors.SizeAll; }
	public Model Model { set { model = value; Invalidate(); } }
	protected override void OnMouseDown(MouseEventArgs e) { last = e.Location; base.OnMouseDown(e); }
	protected override void OnMouseMove(MouseEventArgs e)
	{
		if (e.Button != MouseButtons.Left) return;
		yaw += (e.X - last.X) * 0.01f;
		pitch = Math.Max(0.05f, Math.Min(1.45f, pitch + (e.Y - last.Y) * 0.01f));
		last = e.Location;
		Invalidate();
	}
	protected override void OnPaintBackground(PaintEventArgs e) { }
	protected override void OnPaint(PaintEventArgs e)
	{
		int w = Width, h = Height;
		if (w < 8 || h < 8) return;
		using (var bg = new LinearGradientBrush(new Rectangle(0, 0, w, h), Color.FromArgb(47, 60, 72), Color.FromArgb(32, 41, 50), 90f)) e.Graphics.FillRectangle(bg, 0, 0, w, h);
		if (model == null)
		{
			TextRenderer.DrawText(e.Graphics, "Drop an STL or OBJ file here,\nor press Add model.", Look.Font(11, false), new Rectangle(0, 0, w, h), Color.FromArgb(200, 210, 220),
				TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
			return;
		}
		float[] lo, hi;
		model.Bounds(out lo, out hi);
		float mx = (lo[0] + hi[0]) / 2, my = (lo[1] + hi[1]) / 2, mz = (lo[2] + hi[2]) / 2;
		float r = (float)Math.Sqrt(Math.Pow(hi[0] - lo[0], 2) + Math.Pow(hi[1] - lo[1], 2) + Math.Pow(hi[2] - lo[2], 2)) / 2, scale = Math.Min(w, h) * 0.46f / Math.Max(r, 1e-6f);
		float cy = (float)Math.Cos(yaw), sy = (float)Math.Sin(yaw), cp = (float)Math.Cos(pitch), sp = (float)Math.Sin(pitch);
		Func<float, float, float, PointF> at = delegate(float x, float y, float z)
		{
			x -= mx; y -= my; z -= mz;
			float a = x * cy + z * sy, b = z * cy - x * sy;
			return new PointF(w / 2f + a * scale, h / 2f - (y * cp - b * sp) * scale);
		};
		// The desk, in 5 cm squares
		e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
		using (var p = new Pen(Color.FromArgb(70, 170, 195, 215)))
		{
			float g = 0.05f;
			while (r / g > 14) g *= 2;
			int n = (int)Math.Ceiling(r * 1.25f / g);
			for (int i = -n; i <= n; ++i)
			{
				e.Graphics.DrawLine(p, at(mx + i * g, lo[1], mz - n * g), at(mx + i * g, lo[1], mz + n * g));
				e.Graphics.DrawLine(p, at(mx - n * g, lo[1], mz + i * g), at(mx + n * g, lo[1], mz + i * g));
			}
		}
		var px = new int[w * h];
		var depth = new float[w * h];
		float[] v = model.V;
		for (int i = 0; i < v.Length; i += 9)
		{
			float ax, ay, az, bx, by, bz, qx, qy, qz;
			View(v, i, mx, my, mz, cy, sy, cp, sp, scale, w, h, out ax, out ay, out az);
			View(v, i + 3, mx, my, mz, cy, sy, cp, sp, scale, w, h, out bx, out by, out bz);
			View(v, i + 6, mx, my, mz, cy, sy, cp, sp, scale, w, h, out qx, out qy, out qz);
			float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
			if (Math.Abs(area) < 1e-6f) continue;
			// Light from above left; both sides are lit, because scans often have their surfaces the wrong way round
			float nx = (by - ay) * (qz - az) - (bz - az) * (qy - ay), ny = (bz - az) * (qx - ax) - (bx - ax) * (qz - az), nz = area, nl = (float)Math.Sqrt(nx * nx + ny * ny + nz * nz);
			float light = 0.32f + 0.68f * Math.Abs((nx * -0.35f + ny * -0.65f + nz * 0.67f * Math.Sign(area)) / nl);
			int col = unchecked((int)0xff000000) | (int)(134 * light) << 16 | (int)(188 * light) << 8 | (int)(226 * light);
			int x0 = Math.Max(0, (int)Math.Min(ax, Math.Min(bx, qx))), x1 = Math.Min(w - 1, (int)Math.Max(ax, Math.Max(bx, qx)) + 1);
			int y0 = Math.Max(0, (int)Math.Min(ay, Math.Min(by, qy))), y1 = Math.Min(h - 1, (int)Math.Max(ay, Math.Max(by, qy)) + 1);
			for (int y = y0; y <= y1; ++y)
				for (int x = x0; x <= x1; ++x)
				{
					float X = x + 0.5f, Y = y + 0.5f;
					float l1 = ((X - ax) * (qy - ay) - (Y - ay) * (qx - ax)) / area, l2 = ((bx - ax) * (Y - ay) - (by - ay) * (X - ax)) / area, l0 = 1 - l1 - l2;
					if (l0 < 0 || l1 < 0 || l2 < 0) continue;
					float d = l0 * az + l1 * bz + l2 * qz + 1e5f; // larger is nearer
					int o = y * w + x;
					if (d > depth[o]) { depth[o] = d; px[o] = col; }
				}
		}
		using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb))
		{
			BitmapData bd = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
			for (int y = 0; y < h; ++y) Marshal.Copy(px, y * w, new IntPtr(bd.Scan0.ToInt64() + y * bd.Stride), w);
			bmp.UnlockBits(bd);
			e.Graphics.DrawImage(bmp, new Rectangle(0, 0, w, h));
		}
		TextRenderer.DrawText(e.Graphics, "Drag to look around. The grid is your desk.", Look.Font(8.5f, false), new Point(Look.S(8), h - Look.S(22)), Color.FromArgb(190, 201, 212));
	}
	static void View(float[] v, int i, float mx, float my, float mz, float cy, float sy, float cp, float sp, float scale, int w, int h, out float X, out float Y, out float Z)
	{
		float x = v[i] - mx, y = v[i + 1] - my, z = v[i + 2] - mz, a = x * cy + z * sy, b = z * cy - x * sy;
		X = w / 2f + a * scale;
		Y = h / 2f - (y * cp - b * sp) * scale;
		Z = (y * sp + b * cp) * scale;
	}
}

class EquipmentTracker : Form
{
	const string AppVersion = "0.6", TwoCameraVersion = "0.5", Package = "local.avxr.qr", LayerJson = "XR_APILAYER_GMO_alpha_views_xr.json", LayersKey = @"SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit";
	static readonly bool Windows = Environment.OSVersion.Platform == PlatformID.Win32NT; // elsewhere only for trying the window out

	readonly string kit, data;
	readonly List<Model> models = new List<Model>();
	readonly Dictionary<int, string[]> notes = new Dictionary<int, string[]>(); // slot: unit, name (equipment.txt)
	string installedApp = "";

	readonly Label nextTitle = new Label(), nextText = new Label(), size = new Label(), hint = new Label();
	readonly Panel nextBar = new Panel();
	readonly ListBox list = new ListBox();
	readonly Preview preview = new Preview();
	readonly TextBox nameBox = new TextBox(), log = new TextBox();
	readonly ComboBox unitBox = new ComboBox();
	readonly NumericUpDown marginBox = new NumericUpDown();
	readonly FlowLayoutPanel edit = new FlowLayoutPanel();
	readonly StateRow layerRow, appRow, trackerRow, testRow, headsetRow, picturesRow, gameRow, itemsRow;
	readonly FlatButton layerButton, layerOff, appButton, openButton, trackerButton, testButton, picturesButton;
	readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer { Interval = 500 };
	bool filling, busy;
	int tick;

	// What the tracker said
	Process tracker, test;
	bool quest, twoCameras, game, oldApp, pictures;
	double rate, age;
	string trackerEnd = "", testEnd = "";
	readonly Dictionary<int, double> score = new Dictionary<int, double>(); // items in view now
	readonly HashSet<int> placed = new HashSet<int>();                      // found since the tracker was started

	EquipmentTracker()
	{
		kit = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\', '/');
		data = Environment.GetEnvironmentVariable("ALPHA_VIEWS_DIR");
		if (string.IsNullOrEmpty(data) || Windows) data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "AlphaViewsXR");
		Directory.CreateDirectory(data);

		using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) Look.Dpi = Windows ? g.DpiX / 96f : 1;
		AutoScaleMode = AutoScaleMode.None;
		Text = "Equipment Tracker";
		Font = Look.Font(9.5f, false);
		BackColor = Look.Back;
		ForeColor = Look.Text;
		Rectangle area = Screen.PrimaryScreen.WorkingArea;
		ClientSize = new Size(Math.Min(Look.S(1180), area.Width - 20), Math.Min(Look.S(790), area.Height - 50));
		MinimumSize = new Size(Math.Min(Look.S(960), area.Width), Math.Min(Look.S(640), area.Height));
		StartPosition = FormStartPosition.CenterScreen;
		AllowDrop = true;
		try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

		layerButton = new FlatButton("Switch on", true, delegate { SetLayer(true); });
		layerOff = new FlatButton("Switch off", false, delegate { SetLayer(false); });
		appButton = new FlatButton("Install app", true, InstallApp);
		openButton = new FlatButton("Open in headset", false, OpenApp);
		trackerButton = new FlatButton("Start tracker", true, ToggleTracker);
		testButton = new FlatButton("Start VR test", true, ToggleTest);
		picturesButton = new FlatButton("Save camera pictures", false, SavePictures);
		foreach (var b in new[] { layerButton, layerOff, appButton, openButton, trackerButton, testButton }) b.Margin = new Padding(Look.S(6), 0, 0, 0);
		layerRow = new StateRow("Cutouts in VR games", layerOff, layerButton);
		appRow = new StateRow("Headset app", openButton, appButton);
		trackerRow = new StateRow("Tracker", trackerButton);
		testRow = new StateRow("VR test", testButton);
		headsetRow = new StateRow("Headset is connected");
		picturesRow = new StateRow("Camera pictures arrive");
		gameRow = new StateRow("VR test or game is running");
		itemsRow = new StateRow("Items are found");
		appRow.Set(Look.Grey, "", "Connect the Quest by USB, then press Install app.");

		var root = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2, Padding = new Padding(Look.S(14), Look.S(12), Look.S(14), 0) };
		root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 47));
		root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 53));
		root.RowStyles.Add(new RowStyle(SizeType.Absolute, Look.S(84)));
		root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
		Control head = Header();
		root.Controls.Add(head, 0, 0);
		root.SetColumnSpan(head, 2);
		Control left = ModelCard();
		left.Margin = new Padding(0, 0, Look.S(12), Look.S(12));
		root.Controls.Add(left, 0, 1);
		root.Controls.Add(RightSide(), 1, 1);
		Controls.Add(root);

		DragEnter += delegate(object s, DragEventArgs e) { if (e.Data.GetDataPresent(DataFormats.FileDrop)) e.Effect = DragDropEffects.Copy; };
		DragDrop += delegate(object s, DragEventArgs e) { AddModels((string[])e.Data.GetData(DataFormats.FileDrop)); };
		timer.Tick += delegate { Tick(); };
		ReadNotes();
		LoadModels(0);
		Tick();
		timer.Start();
	}

	// ---------- Layout ----------
	Control Header()
	{
		var p = new Panel { Dock = DockStyle.Fill, BackColor = Look.Card, Margin = new Padding(0, 0, 0, Look.S(12)) };
		nextBar.Dock = DockStyle.Left;
		nextBar.Width = Look.S(6);
		nextTitle.SetBounds(Look.S(20), Look.S(9), Look.S(1100), Look.S(28));
		nextTitle.Font = Look.Font(13.5f, true);
		nextText.SetBounds(Look.S(21), Look.S(38), Look.S(1100), Look.S(24));
		nextText.Font = Look.Font(10, false);
		nextText.ForeColor = Look.Soft;
		nextTitle.Anchor = nextText.Anchor = AnchorStyles.Left | AnchorStyles.Top;
		nextTitle.AutoEllipsis = nextText.AutoEllipsis = true;
		p.Resize += delegate { nextTitle.Width = nextText.Width = Math.Max(50, p.Width - Look.S(34)); };
		p.Controls.Add(nextTitle);
		p.Controls.Add(nextText);
		p.Controls.Add(nextBar);
		return p;
	}
	static FlowLayoutPanel Flow()
	{
		return new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Dock = DockStyle.Top, Margin = new Padding(0, Look.S(8), 0, 0), BackColor = Look.Card };
	}
	static Label Small(string t) { return new Label { Text = t, AutoSize = true, ForeColor = Look.Soft, Margin = new Padding(0, Look.S(6), Look.S(5), 0) }; }

	Control ModelCard()
	{
		var c = new Card("My equipment");
		list.Dock = DockStyle.Fill;
		list.DrawMode = DrawMode.OwnerDrawFixed;
		list.ItemHeight = Look.S(38);
		list.BorderStyle = BorderStyle.None;
		list.IntegralHeight = false;
		list.Margin = new Padding(0);
		list.DrawItem += DrawModel;
		list.SelectedIndexChanged += delegate { ShowModel(); };
		c.Add(list, 30);
		var buttons = Flow();
		buttons.Controls.Add(new FlatButton("Add model (STL, OBJ)", true, ChooseModels));
		buttons.Controls.Add(new FlatButton("Remove", false, RemoveModel));
		var more = new LinkLabel { Text = "Desk areas and QR codes", AutoSize = true, LinkColor = Look.Blue, Margin = new Padding(Look.S(4), Look.S(8), 0, 0) };
		more.LinkClicked += delegate { Open(Path.Combine(kit, "cutout-maker.html")); };
		buttons.Controls.Add(more);
		c.Add(buttons, 0);
		preview.Dock = DockStyle.Fill;
		preview.Margin = new Padding(0, Look.S(10), 0, 0);
		c.Add(preview, 70);

		size.AutoSize = true;
		size.Font = Look.Font(10, true);
		size.Margin = new Padding(0, Look.S(8), 0, 0);
		c.Add(size, 0);
		edit.AutoSize = true;
		edit.AutoSizeMode = AutoSizeMode.GrowAndShrink;
		edit.Dock = DockStyle.Top;
		edit.Margin = new Padding(0, Look.S(4), 0, 0);
		edit.Padding = new Padding(0, 0, 0, Look.S(4));
		nameBox.Width = Look.S(130);
		nameBox.MaxLength = 40;
		nameBox.Margin = new Padding(0, Look.S(3), Look.S(12), 0);
		nameBox.TextChanged += delegate { Change(delegate(Model m) { m.Name = nameBox.Text.Trim(); }, false); };
		unitBox.DropDownStyle = ComboBoxStyle.DropDownList;
		unitBox.Width = Look.S(62);
		unitBox.Items.AddRange(Model.Units);
		unitBox.Margin = new Padding(0, Look.S(3), Look.S(12), 0);
		unitBox.SelectedIndexChanged += delegate { Change(delegate(Model m) { m.SetUnit((string)unitBox.SelectedItem); }, true); };
		marginBox.Width = Look.S(56);
		marginBox.Maximum = 200;
		marginBox.Margin = new Padding(0, Look.S(3), Look.S(12), 0);
		marginBox.ValueChanged += delegate { Change(delegate(Model m) { m.Margin = (float)marginBox.Value / 1000; }, true); };
		edit.Controls.Add(Small("Name"));
		edit.Controls.Add(nameBox);
		edit.Controls.Add(Small("File is in"));
		edit.Controls.Add(unitBox);
		edit.Controls.Add(Small("Margin, mm"));
		edit.Controls.Add(marginBox);
		edit.SetFlowBreak(marginBox, true);
		foreach (Control b in new Control[] {
			new FlatButton("Lay flat", false, delegate { Change(delegate(Model m) { double a = m.LayFlat(); hint.Text = a > 0.3 ? "Laid flat: it was tilted by " + a.ToString("0.0") + "°." : "It already lies flat."; }, true); }),
			new FlatButton("Tip forward", false, delegate { Change(delegate(Model m) { m.TipForward(); }, true); }),
			new FlatButton("Tip sideways", false, delegate { Change(delegate(Model m) { m.TipSideways(); }, true); }) })
		{
			b.Margin = new Padding(0, Look.S(8), Look.S(8), 0);
			edit.Controls.Add(b);
		}
		c.Add(edit, 0);
		hint.AutoSize = true;
		hint.ForeColor = Look.Soft;
		hint.Margin = new Padding(0, Look.S(8), 0, 0);
		c.Resize += delegate { hint.MaximumSize = new Size(Math.Max(60, c.Width - Look.S(30)), 0); };
		c.Add(hint, 0);
		return c;
	}

	Control RightSide()
	{
		var r = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 4, Margin = new Padding(0) };
		r.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
		for (int i = 0; i < 3; ++i) r.RowStyles.Add(new RowStyle(SizeType.AutoSize));
		r.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
		var setup = new Card("Set up once");
		var need = new StateRow("What you need", new FlatButton("Details", false, delegate { Open("https://github.com/vjekoslavdiklic/Alpha-Views-XRQR#what-you-need"); }) { Margin = new Padding(0) });
		need.Set(Look.Blue, "", "Meta Quest 3, and Virtual Desktop on the headset and on this PC.");
		setup.Add(need, 0);
		setup.Add(layerRow, 0);
		setup.Add(appRow, 0);
		var run = new Card("Every time");
		run.Add(trackerRow, 0);
		run.Add(testRow, 0);
		var checks = new Card("Does it work?");
		var grid = new TableLayoutPanel { Dock = DockStyle.Top, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, ColumnCount = 2, RowCount = 2, Margin = new Padding(0), BackColor = Look.Card };
		grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
		grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
		for (int i = 0; i < 2; ++i) grid.RowStyles.Add(new RowStyle(SizeType.AutoSize));
		grid.Controls.Add(headsetRow, 0, 0);
		grid.Controls.Add(picturesRow, 1, 0);
		grid.Controls.Add(gameRow, 0, 1);
		grid.Controls.Add(itemsRow, 1, 1);
		checks.Add(grid, 0);
		foreach (Card c in new[] { setup, run, checks })
		{
			c.AutoSize = true;
			c.AutoSizeMode = AutoSizeMode.GrowAndShrink;
			c.Dock = DockStyle.Top;
			r.Controls.Add(c);
		}
		var lc = new Card("Messages");
		log.Multiline = true;
		log.ReadOnly = true;
		log.ScrollBars = ScrollBars.Vertical;
		log.Dock = DockStyle.Fill;
		log.BorderStyle = BorderStyle.None;
		log.BackColor = Look.Log;
		log.ForeColor = Look.LogText;
		log.Font = new Font("Consolas", 9);
		log.Margin = new Padding(0);
		lc.Add(log, 100);
		var b = Flow();
		b.Controls.Add(new FlatButton("Copy", false, delegate { if (log.TextLength > 0) try { Clipboard.SetText(log.Text); } catch { } }));
		b.Controls.Add(new FlatButton("Open logs folder", false, delegate { Open(data); }));
		b.Controls.Add(picturesButton);
		lc.Add(b, 0);
		r.Controls.Add(lc);
		return r;
	}

	void DrawModel(object sender, DrawItemEventArgs e)
	{
		if (e.Index < 0 || e.Index >= models.Count) return;
		Model m = models[e.Index];
		bool on = (e.State & DrawItemState.Selected) != 0;
		using (var b = new SolidBrush(on ? Color.FromArgb(225, 236, 250) : Look.Card)) e.Graphics.FillRectangle(b, e.Bounds);
		if (on) using (var b = new SolidBrush(Look.Blue)) e.Graphics.FillRectangle(b, e.Bounds.X, e.Bounds.Y, Look.S(3), e.Bounds.Height);
		string state;
		Color c;
		bool flat = Flat(m);
		if (flat) { state = "Place by hand"; c = Look.Soft; }
		else if (tracker == null) { state = "Ready"; c = Look.Soft; }
		else if (score.ContainsKey(m.Slot)) { state = "Found, in view"; c = Look.Green; }
		else if (placed.Contains(m.Slot)) { state = "Found, not in view"; c = Look.Green; }
		else if (quest && game && pictures) { state = "Looking for it"; c = Look.Amber; }
		else { state = "Waiting"; c = Look.Soft; }
		int w = Look.S(140), x = e.Bounds.X + Look.S(12);
		using (Font f = Look.Font(10, true))
			TextRenderer.DrawText(e.Graphics, m.Slot + "   " + Title(m), f, new Rectangle(x, e.Bounds.Y, e.Bounds.Width - w - Look.S(18), e.Bounds.Height), Look.Text,
				TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
		TextRenderer.DrawText(e.Graphics, state, Font, new Rectangle(e.Bounds.Right - w - Look.S(6), e.Bounds.Y, w, e.Bounds.Height), c, TextFormatFlags.VerticalCenter | TextFormatFlags.Right);
	}
	static string Title(Model m) { return m.Name.Length > 0 ? m.Name : "Model " + m.Slot; }
	static bool Flat(Model m) { return m.SizeCm()[1] < 0.8f; } // as QRTracker sees it: a desk area has no shape to find

	// ---------- Models ----------
	string ModelPath(int slot) { return Path.Combine(data, "placed_" + slot + ".eqp"); }
	void ReadNotes()
	{
		try
		{
			foreach (string l in File.ReadAllLines(Path.Combine(data, "equipment.txt")))
			{
				string[] p = l.Split(new[] { '|' }, 3);
				int n;
				if (p.Length == 3 && int.TryParse(p[0], out n)) notes[n] = new[] { p[1], p[2] };
				else if (p.Length == 2 && p[0] == "app") installedApp = p[1];
			}
		}
		catch { }
	}
	void WriteNotes()
	{
		foreach (Model m in models) notes[m.Slot] = new[] { m.Unit, m.Name };
		try { File.WriteAllLines(Path.Combine(data, "equipment.txt"), notes.OrderBy(n => n.Key).Select(n => n.Key + "|" + n.Value[0] + "|" + n.Value[1]).Concat(new[] { "app|" + installedApp })); } catch { }
	}
	readonly Dictionary<int, DateTime> stamps = new Dictionary<int, DateTime>();
	void LoadModels(int select)
	{
		if (select == 0 && Selected != null) select = Selected.Slot;
		models.Clear();
		stamps.Clear();
		for (int i = 1; i <= 8; ++i)
		{
			if (!File.Exists(ModelPath(i))) continue;
			stamps[i] = File.GetLastWriteTimeUtc(ModelPath(i));
			try
			{
				Model m = Model.Load(ModelPath(i));
				m.Slot = i;
				string[] n;
				if (notes.TryGetValue(i, out n)) { if (Model.Units.Contains(n[0])) m.Unit = n[0]; m.Name = n[1]; }
				models.Add(m);
			}
			catch (Exception e) { Say("Model " + i + " can't be read: " + e.Message); }
		}
		list.BeginUpdate();
		list.Items.Clear();
		foreach (Model m in models) list.Items.Add(m);
		list.EndUpdate();
		int at = models.FindIndex(m => m.Slot == select);
		if (models.Count > 0) list.SelectedIndex = Math.Max(0, at);
		ShowModel();
	}
	Model Selected { get { int i = list.SelectedIndex; return i >= 0 && i < models.Count ? models[i] : null; } }
	void ShowModel()
	{
		Model m = Selected;
		filling = true;
		edit.Enabled = m != null;
		preview.Model = m;
		nameBox.Text = m == null ? "" : m.Name;
		unitBox.SelectedItem = m == null ? "mm" : m.Unit;
		marginBox.Value = m == null ? 15 : (decimal)Math.Max(0, Math.Min(200, Math.Round(m.Margin * 1000)));
		filling = false;
		ShowSize();
	}
	void ShowSize()
	{
		Model m = Selected;
		if (m == null) { size.Text = "No model yet"; hint.Text = "Add a 3D scan of your joystick, mouse or throttle in its real size."; return; }
		float[] s = m.SizeCm();
		float big = Math.Max(s[0], Math.Max(s[1], s[2]));
		size.Text = string.Format("Real size: {0:0.0} wide, {1:0.0} high, {2:0.0} deep, in cm", s[0], s[1], s[2]);
		size.ForeColor = big < 3 || big > 80 ? Look.Red : Look.Text;
		hint.ForeColor = size.ForeColor == Look.Red ? Look.Red : Look.Soft;
		hint.Text = size.ForeColor == Look.Red ? "This size looks wrong. Change \"File is in\" until it matches the real item."
			: Flat(m) ? "Flat areas have no shape to find. Place it by hand in VR with Ctrl+Alt+E."
			: "Is the size right? Does it stand on the grid as on your desk?";
	}
	void Change(Action<Model> what, bool shape)
	{
		Model m = Selected;
		if (filling || m == null) return;
		if (shape) ShowSize();
		float[] was = m.V;
		what(m);
		string said = hint.Text;
		try { if (shape) Save(m); } catch (Exception e) { Say("Couldn't save the model: " + e.Message); }
		WriteNotes();
		preview.Model = m;
		if (shape && !ReferenceEquals(was, m.V)) { ShowSize(); hint.Text = said; } else if (shape) ShowSize();
		list.Invalidate();
	}
	void Save(Model m) { m.Save(ModelPath(m.Slot)); stamps[m.Slot] = File.GetLastWriteTimeUtc(ModelPath(m.Slot)); }

	void ChooseModels()
	{
		using (var d = new OpenFileDialog { Filter = "3D models (*.stl, *.obj)|*.stl;*.obj", Multiselect = true, Title = "Add models of your equipment" })
			if (d.ShowDialog(this) == DialogResult.OK) AddModels(d.FileNames);
	}
	void AddModels(string[] files)
	{
		files = files.Where(f => f.EndsWith(".stl", StringComparison.OrdinalIgnoreCase) || f.EndsWith(".obj", StringComparison.OrdinalIgnoreCase)).ToArray();
		if (files.Length == 0) { hint.Text = "Only STL and OBJ files can be added."; return; }
		UseWaitCursor = true;
		hint.Text = "Reading the model...";
		Later(delegate
		{
			foreach (string file in files)
			{
				string f = file;
				Model m = null;
				string error = null;
				try { m = Model.Import(f); }
				catch (OutOfMemoryException) { error = "the file is too large"; }
				catch (Exception e) { error = e.Message; }
				Here(delegate { AddModel(m, Path.GetFileName(f), error); });
			}
			Here(delegate { UseWaitCursor = false; });
		});
	}
	void AddModel(Model m, string file, string error)
	{
		if (m != null)
		{
			int slot = Enumerable.Range(1, 8).FirstOrDefault(i => !File.Exists(ModelPath(i)));
			if (slot == 0) error = "there are already eight models. Remove one first";
			else
			{
				m.Slot = slot;
				m.Start[0] = new[] { 0f, 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f, 1f }[slot - 1]; // side by side until they are found
				try
				{
					Save(m);
					notes[slot] = new[] { m.Unit, m.Name };
					WriteNotes();
					LoadModels(slot);
					Say("Added " + file + " as model " + slot + ".");
				}
				catch (Exception e) { error = e.Message; }
			}
		}
		if (error == null) return;
		ShowSize();
		Say("Couldn't add " + file + ": " + error + ".");
		Tell("Couldn't add " + file + ":\n" + error + ".", MessageBoxIcon.Warning);
	}
	void RemoveModel()
	{
		Model m = Selected;
		if (m == null || MessageBox.Show(this, "Remove " + Title(m) + "?\n\nIts file is moved into the folder \"removed\", so you can bring it back.", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) return;
		try
		{
			string dir = Path.Combine(data, "removed");
			Directory.CreateDirectory(dir);
			File.Move(ModelPath(m.Slot), Path.Combine(dir, "placed_" + m.Slot + "_" + DateTime.Now.ToString("yyyyMMdd_HHmmss") + ".eqp"));
			Say("Removed " + Title(m) + ".");
			notes.Remove(m.Slot);
			models.Remove(m);
			placed.Remove(m.Slot);
			WriteNotes();
			LoadModels(0);
		}
		catch (Exception e) { Tell("Couldn't remove it:\n" + e.Message, MessageBoxIcon.Warning); }
	}

	// ---------- Cutouts in games: the OpenXR layer ----------
	string LayerPath { get { return Path.Combine(kit, "Alpha Views XR QR", LayerJson); } }
	bool layerOn;
	string otherLayer = "";
	void CheckLayer()
	{
		layerOn = false;
		otherLayer = "";
		if (!Windows) { layerOn = Environment.GetEnvironmentVariable("TRY_LAYER") == "1"; }
		else try
			{
				foreach (RegistryHive h in new[] { RegistryHive.LocalMachine, RegistryHive.CurrentUser })
					using (RegistryKey b = RegistryKey.OpenBaseKey(h, RegistryView.Registry64))
					using (RegistryKey k = b.OpenSubKey(LayersKey))
					{
						if (k == null) continue;
						foreach (string n in k.GetValueNames())
							if (n.EndsWith(LayerJson, StringComparison.OrdinalIgnoreCase) && k.GetValue(n) is int && (int)k.GetValue(n) == 0 && File.Exists(n))
							{
								if (string.Equals(Path.GetFullPath(n), Path.GetFullPath(LayerPath), StringComparison.OrdinalIgnoreCase)) layerOn = true;
								else otherLayer = n;
							}
					}
			}
			catch (Exception e) { layerRow.Set(Look.Red, "!", "Couldn't check: " + e.Message); return; }
		if (!layerOn) layerRow.Set(otherLayer.Length > 0 ? Look.Amber : Look.Grey, otherLayer.Length > 0 ? "!" : "", otherLayer.Length > 0 ? "Another copy is on: " + Path.GetDirectoryName(otherLayer) : "Off. Windows will ask for permission.");
		else if (otherLayer.Length > 0) layerRow.Set(Look.Amber, "!", "Two copies are on. Press Switch on to keep only this one.");
		else layerRow.Set(Look.Green, "ok", "On. Don't move this folder.");
		layerButton.Visible = !layerOn || otherLayer.Length > 0;
		layerOff.Visible = layerOn;
	}
	void SetLayer(bool on)
	{
		if (!Windows) { Say("Only on Windows."); return; }
		if (on && !File.Exists(LayerPath)) { Tell("This file is missing:\n" + LayerPath + "\n\nKeep Equipment Tracker in the kit folder.", MessageBoxIcon.Warning); return; }
		if (on && otherLayer.Length > 0 && MessageBox.Show(this, "Another copy of Alpha Views XR is on:\n" + otherLayer + "\n\nOnly one can work. Switch that one off and use this one?", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) return;
		try
		{
			// The list belongs to all users, so this needs an administrator: the same program, only for this step
			using (Process p = Process.Start(new ProcessStartInfo(Application.ExecutablePath, on ? "--layer-on" : "--layer-off") { Verb = "runas", UseShellExecute = true }))
			{
				p.WaitForExit();
				if (p.ExitCode != 0) Tell("Windows didn't allow the change.", MessageBoxIcon.Warning);
			}
		}
		catch (System.ComponentModel.Win32Exception) { Say("Cancelled: nothing was changed."); }
		CheckLayer();
		Say(layerOn ? "Cutouts are on for VR games. Restart a game that is running." : "Cutouts are off for VR games.");
	}
	static int ChangeLayer(bool on)
	{
		try
		{
			string mine = Path.Combine(AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'), "Alpha Views XR QR", LayerJson);
			using (RegistryKey b = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64))
			using (RegistryKey k = b.CreateSubKey(LayersKey))
			{
				foreach (string n in k.GetValueNames())
				{
					if (!n.EndsWith(LayerJson, StringComparison.OrdinalIgnoreCase)) continue;
					if (string.Equals(n, mine, StringComparison.OrdinalIgnoreCase)) k.DeleteValue(n, false);
					else if (on) k.SetValue(n, 1, RegistryValueKind.DWord); // 1 = known, but switched off
				}
				if (on) k.SetValue(mine, 0, RegistryValueKind.DWord);
			}
			return 0;
		}
		catch { return 1; }
	}

	// ---------- Headset app ----------
	string adb = "";
	string FindAdb()
	{
		if (File.Exists(adb)) return adb;
		string pf = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), la = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), ad = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
		var c = new List<string> { Environment.GetEnvironmentVariable("ADB") ?? "" };
		foreach (string hub in new[] { "Meta VR Developer Hub", "Meta Quest Developer Hub" })
			foreach (string root in new[] { pf, Path.Combine(la, "Programs") }) c.Add(Path.Combine(root, hub, "resources", "bin", "adb.exe"));
		c.Add(Path.Combine(la, "Android", "Sdk", "platform-tools", "adb.exe"));
		c.Add(Path.Combine(ad, "SideQuest", "platform-tools", "adb.exe"));
		foreach (string d in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator)) try { c.Add(Path.Combine(d.Trim('"'), "adb.exe")); } catch { }
		return adb = c.FirstOrDefault(File.Exists) ?? "";
	}
	string Adb(string args, int seconds)
	{
		var all = new StringBuilder();
		using (var p = new Process { StartInfo = new ProcessStartInfo(adb, (serial.Length > 0 ? "-s " + serial + " " : "") + args) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true } })
		{
			DataReceivedEventHandler h = delegate(object s, DataReceivedEventArgs e) { if (e.Data != null) lock (all) all.AppendLine(e.Data); };
			p.OutputDataReceived += h;
			p.ErrorDataReceived += h;
			p.Start();
			p.BeginOutputReadLine();
			p.BeginErrorReadLine();
			if (!p.WaitForExit(seconds * 1000)) { try { p.Kill(); } catch { } throw new Exception("The headset didn't answer. Unplug the cable, plug it in again and retry."); }
			Thread.Sleep(150); // the last lines
		}
		lock (all) return all.ToString();
	}
	bool NeedAdb()
	{
		if (FindAdb().Length == 0)
		{
			if (MessageBox.Show(this, "The program \"adb\" is needed to install apps on the headset. It comes with Meta's Developer Hub, SideQuest or the Android platform tools.\n\nOK: choose adb.exe yourself, if you have it.\nCancel: install Meta's Developer Hub first (the download page opens).", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Information) != DialogResult.OK)
			{
				Open("https://developers.meta.com/horizon/downloads/package/oculus-developer-hub-win/");
				return false;
			}
			using (var d = new OpenFileDialog { Filter = "adb.exe|adb.exe", Title = "Where is adb.exe?" }) if (d.ShowDialog(this) == DialogResult.OK) adb = d.FileName;
			if (!File.Exists(adb)) return false;
		}
		return true;
	}
	bool DesktopClosed() // the headset app must come first, or Virtual Desktop can hang
	{
		return MessageBox.Show(this, "Is Virtual Desktop closed in the headset?\n\nIf it is running when the headset app opens, Virtual Desktop can stop responding. Close it now, and open it again after you press Start tracking.\n\nOK: it is closed, go on.", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Information) == DialogResult.OK;
	}
	void OpenApp()
	{
		if (busy || !DesktopClosed() || !NeedAdb()) return;
		busy = true;
		openButton.Enabled = appButton.Enabled = false;
		appRow.Set(Look.Blue, "...", "Looking for the headset...");
		Later(delegate
		{
			string problem;
			try
			{
				problem = Headset();
				if (problem == null)
				{
					string r = Adb("shell am start -n " + Package + "/.MainActivity", 30);
					if (r.Contains("does not exist")) problem = "The app isn't on this headset. Press Install app first.";
					else if (r.Contains("Error")) problem = "The headset didn't open the app: " + r.Trim();
				}
			}
			catch (Exception e) { problem = e.Message; }
			Here(delegate
			{
				busy = false;
				openButton.Enabled = appButton.Enabled = true;
				if (problem == null) Say("The app is open in the headset. Press Start tracking there, then open Virtual Desktop.");
				else { appRow.Set(Look.Red, "!", problem); appProblem = problem; Say(problem); }
			});
		});
	}
	string serial = "", appProblem = "";
	// The connected headset, by USB, or by Wi-Fi if that is switched on in Meta's Developer Hub. Null: found
	string Headset()
	{
		// Its background part must not inherit our pipes, or reading them would never end
		using (Process p = Process.Start(new ProcessStartInfo(adb, "start-server") { UseShellExecute = false, CreateNoWindow = true })) p.WaitForExit(20000);
		serial = "";
		string[] dev = Adb("devices", 20).Split('\n').Select(l => l.Trim()).Where(l => l.Contains("\t")).OrderBy(l => l.Contains(":") ? 1 : 0).ToArray();
		if (dev.Length == 0) return "No headset found. Connect it with a USB data cable, switch it on, and turn on developer mode in the Meta Horizon phone app. This needs a free Meta developer account.";
		string[] ready = dev.Where(d => d.EndsWith("\tdevice")).ToArray();
		if (ready.Length == 0) return "Put the headset on and allow USB debugging. Then try again.";
		if (ready.Count(d => !d.Contains(":")) > 1) return "More than one headset or phone is connected by USB. Leave only the Quest.";
		serial = ready[0].Split('\t')[0];
		return null;
	}
	void InstallApp()
	{
		if (busy) return;
		string apk = Path.Combine(kit, "QR extras", "EquipmentQRTracker.apk");
		if (!File.Exists(apk)) { Tell("This file is missing:\n" + apk, MessageBoxIcon.Warning); return; }
		if (!NeedAdb() || !DesktopClosed()) return;
		busy = true;
		appButton.Enabled = false;
		appRow.Set(Look.Blue, "...", "Looking for the headset...");
		Later(delegate
		{
			string problem = null;
			try { problem = Install(apk, false); }
			catch (Exception e) { problem = e.Message; }
			Here(delegate
			{
				busy = false;
				appButton.Enabled = true;
				if (problem == "other key")
				{
					if (MessageBox.Show(this, "The headset has this app from another source, so it can't be updated.\n\nRemove the old app and install this one? Only its setting for the PC address is lost.", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) == DialogResult.OK)
					{
						busy = true;
						appButton.Enabled = false;
						Later(delegate
						{
							string p2;
							try { p2 = Install(apk, true); } catch (Exception e) { p2 = e.Message; }
							Here(delegate { busy = false; appButton.Enabled = true; AppDone(p2); });
						});
					}
					else AppDone("Not installed: the old app is still there.");
				}
				else AppDone(problem);
			});
		});
	}
	void AppDone(string problem)
	{
		appProblem = problem ?? "";
		if (problem == null) { installedApp = AppVersion; oldApp = false; WriteNotes(); Say("The headset app is installed and open in the headset."); }
		else { appRow.Set(Look.Red, "!", problem); Say(problem); }
	}
	string Install(string apk, bool removeFirst) // null: done
	{
		string none = Headset();
		if (none != null) return none;
		Here(delegate { appRow.Set(Look.Blue, "...", "Installing..."); });
		if (removeFirst) Adb("uninstall " + Package, 60);
		string r = Adb("install -r -g \"" + apk + "\"", 180);
		if (r.Contains("UPDATE_INCOMPATIBLE")) return "other key";
		if (!r.Contains("Success"))
		{
			Here(delegate { Say(r.Trim()); });
			return "The headset refused the app. The reason is under Messages.";
		}
		Adb("shell am start -n " + Package + "/.MainActivity", 30);
		return null;
	}

	// ---------- Tracker ----------
	string Program_(params string[] parts)
	{
		string p = Path.Combine(new[] { kit }.Concat(parts).ToArray());
		return Windows ? p : p.Substring(0, p.Length - 4);
	}
	static bool Alive(Process p) { try { return p != null && !p.HasExited; } catch { return false; } }
	void ToggleTracker() { if (Alive(tracker)) StopTracker(); else StartTracker(); }
	void StartTracker()
	{
		string exe = Program_("QR extras", "QRTracker.exe");
		if (!File.Exists(exe)) { Tell("This file is missing:\n" + exe, MessageBoxIcon.Warning); return; }
		if (Windows && Process.GetProcessesByName("QRTracker").Length > 0) { Tell("The tracker already runs in another window. Close that one first.", MessageBoxIcon.Information); return; }
		quest = twoCameras = game = pictures = oldApp = false;
		score.Clear();
		placed.Clear();
		trackerEnd = "";
		var p = new Process { StartInfo = new ProcessStartInfo(exe, "gui") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardInput = true, RedirectStandardOutput = true, WorkingDirectory = Path.GetDirectoryName(exe) } };
		p.OutputDataReceived += delegate(object s, DataReceivedEventArgs e) { string l = e.Data; if (l != null) Here(delegate { if (p == tracker) Heard(l); }); };
		try { p.Start(); p.BeginOutputReadLine(); tracker = p; }
		catch (Exception e) { Tell("The tracker didn't start:\n" + e.Message, MessageBoxIcon.Warning); }
		Tick();
	}
	void StopTracker()
	{
		Process p = tracker;
		tracker = null;
		if (p == null) return;
		try { p.StandardInput.Close(); if (!p.WaitForExit(1500)) p.Kill(); } catch { }
		Say("Tracker stopped.");
		quest = twoCameras = game = pictures = false;
		score.Clear();
		placed.Clear();
		Tick();
	}
	static readonly Regex Status = new Regex(@"Shapes found:(.*?)(?:\(([\d.]+) pictures a second, ([\d.]+) s old, (both cameras|one camera))"), Item = new Regex(@"(\d) \(([\d.]+)\)"), Found = new Regex(@"^Shape (\d) FOUND");
	void Heard(string l)
	{
		l = l.TrimEnd();
		Match m = Found.Match(l);
		if (m.Success) placed.Add(int.Parse(m.Groups[1].Value));
		if (l.StartsWith("Quest connected")) { quest = true; if (installedApp.Length == 0) { installedApp = "?"; WriteNotes(); } }
		if (l.StartsWith("Quest not sending")) { quest = pictures = game = false; score.Clear(); }
		if (l.StartsWith("Quest: ")) { Match v = Regex.Match(l, @"app ([\d.]+)"); string now = v.Success ? v.Groups[1].Value : ""; oldApp = Num(now) < Num(TwoCameraVersion); twoCameras = l.Contains("both cameras"); if (installedApp != now) { installedApp = now; WriteNotes(); } }
		if (l.StartsWith("***")) oldApp = true;
		if (l.StartsWith("STOPPED: ")) trackerEnd = l.Substring(9);
		if (l.StartsWith("Codes in view:"))
		{
			score.Clear();
			game = !l.Contains("waiting: start the test scene");
			Match s = Status.Match(l);
			pictures = s.Success;
			if (s.Success)
			{
				foreach (Match i in Item.Matches(s.Groups[1].Value)) { int n = int.Parse(i.Groups[1].Value); score[n] = Num(i.Groups[2].Value); placed.Add(n); }
				rate = Num(s.Groups[2].Value);
				age = Num(s.Groups[3].Value);
				twoCameras = s.Groups[4].Value == "both cameras";
			}
			else game = false;
			list.Invalidate();
			return; // shown above, every 2 seconds
		}
		if (l.StartsWith("***")) l = "The headset app is old. Connect the Quest by USB and press Install app.";
		if (l.Length > 0 && !l.StartsWith("Press Enter") && !l.StartsWith("Two cameras") && !l.StartsWith("Keep this window") && !l.StartsWith("Version") && !l.StartsWith("Camera: f")) Say(l);
	}
	static double Num(string s) { double d; double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out d); return d; }
	void SavePictures()
	{
		if (MessageBox.Show(this, "Save the next five camera pictures in the logs folder?\n\nThey show your room. Nobody gets them unless you send them.", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) return;
		try { tracker.StandardInput.WriteLine(); tracker.StandardInput.Flush(); } catch { }
	}

	// ---------- VR test ----------
	void ToggleTest()
	{
		if (Alive(test))
		{
			Process p = test;
			test = null;
			testEnd = "";
			try { if (!p.CloseMainWindow() || !p.WaitForExit(2500)) p.Kill(); } catch { }
			Tick();
			return;
		}
		string exe = Program_("Alpha Views XR QR", "AlphaViewsXRTest.exe");
		if (!File.Exists(exe)) { Tell("This file is missing:\n" + exe, MessageBoxIcon.Warning); return; }
		testEnd = "";
		try { test = Process.Start(new ProcessStartInfo(exe) { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetDirectoryName(exe) }); Say("VR test started. Its keys: 3 blue background, R recentre, Esc quit."); }
		catch (Exception e) { Tell("The VR test didn't start:\n" + e.Message, MessageBoxIcon.Warning); }
		Tick();
	}
	void TestEnded(int code)
	{
		if (code == 0) { Say("VR test closed."); return; }
		string t = "";
		try { t = File.ReadAllText(Path.Combine(data, "test_scene_log.txt")); } catch { }
		testEnd = t.Contains("-35") || t.Contains("FORM_FACTOR") ? "The headset isn't connected. Connect Virtual Desktop first, then start the test again."
			: t.Contains("xrCreateInstance") ? "No VR runtime. Start Virtual Desktop Streamer and choose VDXR in its options." : "The test stopped. The reason is under Messages.";
		string[] lines = t.Split('\n').Select(l => l.Trim()).Where(l => l.Length > 0).ToArray();
		foreach (string l in lines.Skip(Math.Max(0, lines.Length - 3))) Say("VR test: " + l);
	}

	// ---------- State ----------
	bool streamer = true;
	void Tick()
	{
		if (++tick % 6 == 1) // every 3 seconds: things that other programs can change
		{
			if (Windows) streamer = Process.GetProcessesByName("VirtualDesktop.Streamer").Length > 0;
			CheckLayer();
			bool changed = false;
			for (int i = 1; i <= 8; ++i)
			{
				DateTime t;
				bool have = File.Exists(ModelPath(i)), had = stamps.TryGetValue(i, out t);
				changed |= have != had || have && File.GetLastWriteTimeUtc(ModelPath(i)) != t;
			}
			if (changed) LoadModels(0);
		}
		if (tracker != null && !Alive(tracker))
		{
			tracker = null;
			quest = game = pictures = false;
			score.Clear();
			if (trackerEnd.Length == 0) trackerEnd = "It stopped by itself. Start it again.";
		}
		if (test != null && !Alive(test)) { int code = 1; try { code = test.ExitCode; } catch { } test = null; TestEnded(code); }

		bool on = tracker != null;
		if (game) testEnd = "";
		trackerButton.Text = on ? "Stop tracker" : "Start tracker";
		trackerButton.Main = !on;
		testButton.Text = test != null ? "Stop VR test" : "Start VR test";
		testButton.Main = test == null;
		picturesButton.Enabled = on && pictures;
		if (on) trackerRow.Set(Look.Green, "ok", "Running. Leave this window open while you fly.");
		else if (trackerEnd.Length > 0) trackerRow.Set(Look.Red, "!", trackerEnd);
		else trackerRow.Set(Look.Grey, "", "Finds your equipment in the headset's camera pictures.");
		if (test != null) testRow.Set(Look.Green, "ok", "Running. Click its window, then: 3 blue background, R recentre, Esc quit.");
		else if (testEnd.Length > 0) testRow.Set(Look.Red, "!", testEnd);
		else testRow.Set(Look.Grey, "", "A simple scene to try the cutouts without your simulator.");
		if (quest) appProblem = "";
		if (!busy)
		{
			if (appProblem.Length > 0) appRow.Set(Look.Red, "!", appProblem);
			else if (oldApp) appRow.Set(Look.Amber, "!", "The headset has another version. Connect it by USB and press Install app.");
			else if (installedApp == AppVersion) { appRow.Set(Look.Green, "ok", "Installed, version " + AppVersion + "."); }
			else if (installedApp.Length > 0 && installedApp != "?") appRow.Set(Look.Green, "ok", "Version " + installedApp + " works. " + AppVersion + " is here too: press Install app to update.");
			else if (installedApp == "?") appRow.Set(Look.Green, "ok", "Installed.");
			else if (appRow.Detail.Length == 0) appRow.Set(Look.Grey, "", "Connect the Quest by USB, then press Install app.");
			bool need = oldApp || installedApp != AppVersion && installedApp != "?";
			appButton.Text = need ? "Install app" : "Install again";
			appButton.Main = need;
		}

		Model[] shapes = models.Where(m => !Flat(m)).ToArray();
		int found = shapes.Count(m => placed.Contains(m.Slot));
		Check(headsetRow, on, quest, "Connected.", "Press Start tracking in the headset app.");
		if (on && pictures) picturesRow.Set(age > 1 || rate < 2 ? Look.Amber : Look.Green, age > 1 || rate < 2 ? "!" : "ok",
			string.Format("{0}, {1:0} a second, {2:0.0} s old{3}", twoCameras ? "Both cameras" : "One camera", rate, age, age > 1 || rate < 2 ? ". The Wi-Fi or the PC is busy." : "."));
		else Check(picturesRow, on, false, "", shapes.Length == 0 ? "Add a model first." : "None yet.");
		Check(gameRow, on, game, "Running.", "Start the VR test, or your simulator in VR.");
		string names = string.Join(", ", shapes.Where(m => !placed.Contains(m.Slot)).Select(Title).ToArray());
		Check(itemsRow, on, shapes.Length > 0 && found == shapes.Length, shapes.Length == 1 ? "It is found." : "All " + shapes.Length + " are found.", shapes.Length == 0 ? "Add a model first." : found + " of " + shapes.Length + ". Still missing: " + names + ".");

		// One thing to do next
		if (!layerOn) Next(1, "Switch on the cutouts", "Press Switch on under \"Set up once\", and allow it when Windows asks.");
		else if (models.Count == 0) Next(2, "Add your equipment", "Press Add model and choose the STL or OBJ file of your joystick or mouse. You can also drop it on this window.");
		else if (oldApp) Next(3, "Update the headset app", "Connect the Quest by USB and press Install app. Then press Start tracking in the headset again.");
		else if (installedApp.Length == 0 && !on) Next(3, "Install the headset app", "Connect the Quest by USB and press Install app. Is it already there? Then press Start tracker.");
		else if (!on) Next(4, "Start the tracker", "Press Start tracker. If Windows asks, allow it on private networks.");
		else if (!quest) Next(5, "Start tracking in the headset", "Virtual Desktop must not be running yet. Press Open in headset, or open Library > Unknown Sources > Equipment QR Tracker. Press Start tracking there.");
		else if (shapes.Length == 0) Next(7, "Place your areas by hand", "In VR, press Ctrl+Alt+E, drag each cutout onto the real thing, and press Ctrl+Alt+E again.");
		else if (!game && !streamer) Next(6, "Start Virtual Desktop Streamer", "It must be installed and running on this PC. Then connect Virtual Desktop in the headset.");
		else if (!game) Next(6, "Start the VR test or your simulator", "Connect Virtual Desktop in the headset first. Then press Start VR test, or start your simulator in VR.");
		else if (found < shapes.Length) Next(7, "Look at " + names, "Look from 30 to 100 cm, take your hand off, and move your head slowly to each side. Good light helps.");
		else { nextBar.BackColor = Look.Green; nextTitle.Text = "Everything is found"; nextText.Text = "The cutouts follow your equipment. Leave this window open while you fly."; }
		list.Invalidate();
	}
	static void Check(StateRow r, bool on, bool ok, string yes, string no) { if (ok) r.Set(Look.Green, "ok", yes); else r.Set(on ? Look.Amber : Look.Grey, on ? "..." : "", on ? no : "Start the tracker to check this."); }
	void Next(int step, string title, string text)
	{
		nextBar.BackColor = Look.Blue;
		string t = "Step " + step + " of 7: " + title;
		if (nextTitle.Text != t) nextTitle.Text = t;
		if (nextText.Text != text) nextText.Text = text;
	}

	// ---------- Helpers ----------
	void Say(string t)
	{
		if (log.TextLength > 60000) log.Text = log.Text.Substring(log.TextLength - 30000);
		foreach (string l in t.Replace("\r", "").Split('\n')) log.AppendText((log.TextLength > 0 ? Environment.NewLine : "") + DateTime.Now.ToString("HH:mm:ss ") + l);
	}
	void Tell(string t, MessageBoxIcon icon) { MessageBox.Show(this, t, Text, MessageBoxButtons.OK, icon); }
	void Open(string what) { try { Process.Start(new ProcessStartInfo(what) { UseShellExecute = true }); } catch (Exception e) { Say("Couldn't open " + what + ": " + e.Message); } }
	static void Later(Action a) { ThreadPool.QueueUserWorkItem(delegate { a(); }); }
	void Here(Action a) { try { if (IsHandleCreated && !IsDisposed) BeginInvoke(a); } catch (InvalidOperationException) { } }

	protected override void OnFormClosing(FormClosingEventArgs e)
	{
		if (Alive(tracker) && game && e.CloseReason == CloseReason.UserClosing && MessageBox.Show(this, "Tracking stops when you close this window. Close it?", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) e.Cancel = true;
		base.OnFormClosing(e);
		if (e.Cancel) return;
		timer.Stop();
		StopTracker();
		if (Alive(test)) ToggleTest();
	}

	[DllImport("user32.dll")]
	static extern bool SetProcessDPIAware();
	[STAThread]
	static int Main(string[] args)
	{
		if (args.Length == 1 && args[0] == "--layer-on") return ChangeLayer(true);
		if (args.Length == 1 && args[0] == "--layer-off") return ChangeLayer(false);
		if (args.Length == 3 && args[0] == "--import") { Model m = Model.Import(args[1]); m.Slot = 1; m.Save(args[2]); return 0; } // for tests
		if (Windows) SetProcessDPIAware(); // sharp on large displays
		bool first;
		using (var one = new Mutex(true, "Local\\AlphaViewsEquipmentTracker", out first))
		{
			if (!first) { MessageBox.Show("Equipment Tracker is already open.", "Equipment Tracker"); return 0; }
			Application.EnableVisualStyles();
			Application.SetCompatibleTextRenderingDefault(false);
			Application.Run(new EquipmentTracker());
		}
		return 0;
	}
}

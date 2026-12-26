using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;
namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const string Pixbuf="libgdk_pixbuf-2.0.so.0";
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_new(int space,int alpha,int bits,int width,int height);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_get_pixels(nint image);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_new_from_stream_at_scale(nint stream,int w,int h,int preserve,nint cancel,nint error);
    [DllImport("libgio-2.0.so.0")] static extern nint g_memory_input_stream_new_from_data(nint bytes,nint size,nint destroy);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_image_new_from_pixbuf(nint pixbuf);
    static nint FromTga(TgaThumbnail image)
    {
        for(int i=0;i<image.Bgra.Length;i+=4)
        {
            (image.Bgra[i],image.Bgra[i+2])=(image.Bgra[i+2],image.Bgra[i]);
            image.Bgra[i+3]=255;
        }
        nint pix=gdk_pixbuf_new(0,1,8,image.Width,image.Height);
        if(pix==0)throw new IOException();
        Marshal.Copy(image.Bgra,0,gdk_pixbuf_get_pixels(pix),image.Bgra.Length);
        return pix;
    }
    static nint ReadOriginalImage(Stream stream,int side) => DecodeImage(stream,side,side);
    static nint ReadImage(Stream stream,int side) => DecodeImage(stream,side,side*2/3);
    static nint DecodeImage(Stream stream,int side,int height)
    {
        if(stream.Length is <=0 or >33554432)throw new IOException();
        byte[] data=new byte[(int)stream.Length];
        stream.ReadExactly(data);
        var pin=GCHandle.Alloc(data,GCHandleType.Pinned);
        var input=g_memory_input_stream_new_from_data(pin.AddrOfPinnedObject(),data.Length,0);
        try {return gdk_pixbuf_new_from_stream_at_scale(input,side,height,1,0,0);}
        finally {g_object_unref(input);pin.Free();}
    }
    async Task PreviewImageAsync(string name)
    {
        nint image=await launcher.Library.ReadScreenshotAsync<nint>(name,FromTga,ReadImage,880);
        if(image==0)throw new IOException();
        nint dialog=gtk_dialog_new();
        gtk_window_set_title(dialog,name);
        gtk_window_set_modal(dialog,true);
        gtk_window_set_transient_for(dialog,win);
        gtk_container_add(gtk_dialog_get_content_area(dialog),gtk_image_new_from_pixbuf(image));
        g_object_unref(image);
        gtk_dialog_add_button(dialog,"Close",-7);
        gtk_widget_show_all(dialog);
        gtk_dialog_run(dialog);
        gtk_widget_destroy(dialog);
    }
}

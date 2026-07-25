#include<linux/module.h>
#include<linux/platform_device.h>
#include<linux/spi/spi.h>
#include<linux/of.h>
#include<linux/bits.h>
#include<linux/io.h>
#include<linux/clk.h>

/*----------------------------------------------------------*/
/* SPI Register Offsets                                     */
/*----------------------------------------------------------*/

#define SPI_CS          0x00    /* Control & Status Register */
#define SPI_FIFO        0x04    /* TX/RX FIFO Register */
#define SPI_CLK         0x08    /* Clock Divider Register */
#define SPI_DLEN        0x0C    /* Data Length Register */
#define SPI_LTOH        0x10    /* LOSSI Mode TOH Register */
#define SPI_DC          0x14    /* DMA Control Register */


/*----------------------------------------------------------*/
/* SPI_CS Register Bit Definitions                          */
/*----------------------------------------------------------*/

#define BCM2835_SPI_CS_CS        BIT(0)
#define BCM2835_SPI_CS_CPHA      BIT(2)
#define BCM2835_SPI_CS_CPOL      BIT(3)
#define BCM2835_SPI_CS_CLEAR     BIT(4)
#define BCM2835_SPI_CS_DMAEN     BIT(8)
#define BCM2835_SPI_CS_TA        BIT(7)
#define BCM2835_SPI_CS_DONE      BIT(16)
#define BCM2835_SPI_CS_RXD       BIT(17)
#define BCM2835_SPI_CS_TXD       BIT(18)
#define BCM2835_SPI_CS_RXR       BIT(19)
#define BCM2835_SPI_CS_RXF       BIT(20)

struct my_spi { //this is the spi controllers private data
	void __iomem *regs;
	struct clk *clk;
	int irq;};

static int my_spi_probe(struct platform_device *pdev)
{
	struct spi_controller* ctlr;//generic spi controller obj for linux to identify/know about the spi controller 
//Linux SPI Core
     //   │
      //  ▼
//spi_controller
	struct my_spi *ms;//spicontroller specific private data

	ctlr = spi_alloc_host(&pdev->dev,sizeof(struct my_spi));//this allocates one block of memory for 2 objects
//+----------------------------------+
//| struct spi_controller            |
//+----------------------------------+
//| struct my_spi                    |
//+----------------------------------+
//ctlr stores generic SPI controller information required by the SPI framework, 
//while ms stores hardware-specific information required only by this controller driver.

	if(!ctlr)
		return -ENOMEM;

	ms = spi_controller_get_devdata(ctlr); // this simply returns tne struct spi object from ctlr now ms is the private data for the spi controller
	

        struct resource *res;

	//struct resource tells the driver where the SPI controller's hardware registers are physically located in memory

	res = platform_get_resource(pdev, IORESOURCE_MEM,0);//It retrieves the hardware resource (such as the register memory region) described in the Device Tree. The returned struct resource contains the physical start address, end address, and type of the resource.
							   
//SPI Controller Hardware (BCM2835)

//+-------------------------+
//| Control Register        |
//| Status Register         |
//| Clock Register          |
//| TX FIFO                 |
//| RX FIFO                 |
//+-------------------------+
//Physical Address:
//0x7E204000

	if(!res)
		return -ENODEV;

	ms->regs = ioremap(res->start, resource_size(res));

	ms->clk = clk_get(&pdev->dev, NULL);//just asking the clk
	//ms->clk is of type struct clk*linux has many clocks by passing &pdev->dev we are asking clk for this device 

	if(IS_ERR(ms->clk))
		return PTR_ERR(ms->clk);

	int ret;

	ret = clk_prepare_enable(ms->clk);// to turn on the clk

/******************************************************************/
         	//spi_controller configuration 
		//controller capability
/******************************************************************/

	ctlr->mode_bits = SPI_CPOL | SPI_CPHA;

	ctlr->bits_per_word_mask = SPI_BPW_MASK(8);

	ctlr->num_chipselect = 2;

	ctrl->setup = my_spi_setup;

	ctrl->transfer_one = my_spi_transfer_one;/*when data is transferred this function will be called */
	platform_set_drvdata(pdev, ctlr);

	return spi_register_controller(ctlr);//spi contrtoller is handed over to the linux spi core

}


static int my_spi_setup(struct spi_device *spi)
{
	struct spi_controller *ctlr;
	struct my_spi *ms;

	ctlr = spi->controller;
	ms = spi_controller_get_devdata(ctlr);

	u32 mode = spi->mode;

/*client driver decides the mode
 **********************************************************************
 *The client driver requests the SPI mode, 
 the SPI Core validates it, 
 and the controller driver's setup() callback programs the hardware registers according to spi->mode
 ***************************************************************************
 * Client Driver
spi->mode = SPI_MODE_1
        │
        ▼
spi_setup()
        │
        ▼
SPI Core
        │
Checks ctlr->mode_bits
        │
Supported?
        │
        ▼
my_spi_setup(spi)
        │
Reads spi->mode
        │
        ▼
Programs BCM2835 SPI registers*/


//--------------------------------------------------------------------
	/*configure CPOL & CPHA*/
//---------------------------------------------------------------------

/*
	 * SPI_CS Register (32 bits)

31                                              0
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                    Reserved                  |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
                                              ↑
Bit Position

Bit 7  : TA      (Transfer Active)
Bit 6  : DMAEN   (DMA Enable)
Bit 5  : CLEAR_RX
Bit 4  : CLEAR_TX
Bit 3  : CPOL    (Clock Polarity)
Bit 2  : CPHA    (Clock Phase)
Bit 1  : CS1
Bit 0  : CS0*/

u32 cs;
cs = readl(ms->regs + SPI_CS);

/* Configure CPOL */
    if (spi->mode & SPI_CPOL)
        cs |= BCM2835_SPI_CS_CPOL;
    else
        cs &= ~BCM2835_SPI_CS_CPOL;

    /* Configure CPHA */
    if (spi->mode & SPI_CPHA)
        cs |= BCM2835_SPI_CS_CPHA;
    else
        cs &= ~BCM2835_SPI_CS_CPHA;

    /* Write updated register */
    writel(cs, ms->regs + SPI_CS);
/*--------------------------------------------------------------------
 *    configure spi clock
 -------------------------------------------------------------------- */

u32 speed_hz;

speed_hz = spi->max_speed_hz;
/*the SPI controller hardware generates the SPI clock by dividing its input clock. Therefore, the SPI_CLK register expects a divider value, not the desired frequency itself.*/

u32 core_clk;
u32 divider;

core_clk = clk_get_rate(ms->clk); // gets the SPI clock rate
divider = core_clk / speed_hz;

/*
 clk_get_rate(ms->clk)
        │
        ▼
250 MHz
        │
        ▼
spi->max_speed_hz
        │
        ▼
5 MHz
        │
        ▼
divider = 250 / 5 = 50
        │
        ▼
SPI_CLK Register

*/

writel(divider, ms->regs + SPI_CLK);

return 0;

}

static int my_spi_transfer_one(struct spi_controller *ctlr,
                               struct spi_device *spi,
                               struct spi_transfer *xfer)
{
	struct my_spi *ms;
	ms = spi_controller_get_devdata(ctlr);

	const u8 *tx_buf;
        u8 *rx_buf;
        u32 len;

	tx_buf = xfer->tx_buf;
        rx_buf = xfer->rx_buf;
        len = xfer->len;

	u32 cs;

        cs = readl(ms->regs + SPI_CS);

	cs &= ~0x3; //clear cs
        cs |= spi->chip_select; //select the slave	

	cs |= BCM2835_SPI_CS_TA;//set the transfer active bit
        writel(cs, ms->regs + SPI_CS);

#if 0 //writing one byte
	writel(*tx_buf, ms->regs + SPI_FIFO);//writes into the SPI TX FIFO
	/*-----wait until transfer is complete ------*/

	while (!(readl(ms->regs + SPI_CS) & BCM2835_SPI_CS_DONE))
            cpu_relax();

/*
 Write data to FIFO
        │
        ▼
Hardware starts transfer
        │
        ▼
8 clock pulses generated
        │
        ▼
data transmitted on MOSI
        │
        ▼
1 byte received on MISO
        │
        ▼
DONE bit = 1*/

	*rx_buf = readl(ms->regs + SPI_FIFO);

/* SPI is full-duplex. During each clock pulse, the master shifts out one bit on MOSI while simultaneously receiving one bit on MISO. The slave transmits whatever is already loaded in its transmit shift register; it doesnot automatically echo the data it receives*/
/* Transfer each byte */
#endif

//unsigned int len;

len = xfer->len;

    while (len--)
    {
	    u32 timeout;

	    timeout = jiffies + msecs_to_jiffies(100);
	    /*check wether the buffer has space */

       while(!(readl(ms->regs+SPI_CS)&
		  BCM2835_SPI_CS_TXD))
       {
	       if(time_after(jiffies, timeout))
		       return -TIMEOUT;

	  cpu_relax();
       }

        /* Send one byte */
        if (tx_buf)
            writel(*tx_buf, ms->regs + SPI_FIFO);
	else
	    writel(0x00,ms->regs + SPI_FIFO);/*SPI cannot receive data without transmitting data.*/

/* The dummy byte is not for the slave; it is only used by the master to generate clock pulses so the slave can transmit data back.*/

/*
No TX data
      |
      ▼
No FIFO write
      |
      ▼
No SCLK
      |
      ▼
Slave cannot send data

*/

/*
Dummy TX byte
        |
        ▼
SPI clock starts
        |
        ▼
Slave shifts data out
        |
        ▼
Master receives data
*/

        /* Wait until transfer completes */

	while(!(readl(ms->regs+SPI_CS) & 
			BCM_SPI_CS_DONE))
	{
		if(time_after(jiffies, timeout))
			return -ETIMEOUT;

		cpu_relax();
	}


        while (!(readl(ms->regs + SPI_CS) &
                  BCM2835_SPI_CS_RXD)) /*received byte available for reading */
	{
		if(time_after(jiffies, timeout))
			return -ETIMEOUT;

            cpu_relax();
	}


        /* Receive one byte */
        if (rx_buf)
            *rx_buf = readl(ms->regs + SPI_FIFO);


        /* Move to next byte */
        if (tx_buf)
            tx_buf++;

        if (rx_buf)
            rx_buf++;
    }

    /* Disable SPI transfer */
    cs = readl(ms->regs + SPI_CS);
    cs &= ~BCM2835_SPI_CS_TA;
    writel(cs, ms->regs + SPI_CS);

    return 0;

}

static int my_spi_remove(struct platform_device *pdev)
{
struct spi_controller *ctlr;
struct my_spi *ms;

ctlr = platform_get_drvdata(pdev);

/*private data*/
ms = spi_controller_get_devdata();

/*remove controller from spi core*/
spi_unregister_controller(ctlr);

/*disable spi clock*/
clk_disable_unprepare(ms->clk);

/*release clock handle*/
clk_put(ms->regs);

/*unmap registers*/
iounmap(ms->regs);

ctlr = platform_get_drvdata(pdev);

	return 0;
}

static const struct of_device_id my_spi_of_match[] = {
	{.compatible = "mycompany,my-spi",},
	{ }
};

MODULE_DEVICE_TABLE(of, my_spi_of_match);

static struct platform_driver my_spi_driver = { // this spi controller is available in pi4 soc connected using platform bus
	.probe = my_spi_probe,
	.remove = my_spi_remove,
	.driver = {
		.name = "my_spi",
		.of_match_table = my_spi_of_match,},
};

module_platform_driver(my_spi_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Janakiraman");
MODULE_DESCRIPTION("SIMPLE SPI CONTROLLER DRIVER");
